#include "app/credentials.h"
#include <QtTest>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QTemporaryDir>
#include <QElapsedTimer>
#include <QThread>
#include <atomic>
#include <QtDBus/QDBusConnection>
#include <QtDBus/QDBusConnectionInterface>
#pragma push_macro("signals")
#undef signals
#include <libsecret/secret.h>
#pragma pop_macro("signals")
#include <sys/stat.h>
#include <unistd.h>

using namespace Selection;
namespace {
bool rejectMigration = false;
bool rejectVerification = false;
bool migrationCreated = false;
std::atomic_bool delaySearch = false;
}
extern "C" SecretItem *__real_secret_item_create_sync(SecretCollection *, const SecretSchema *, GHashTable *,
    const gchar *, SecretValue *, SecretItemCreateFlags, GCancellable *, GError **);
extern "C" SecretItem *__wrap_secret_item_create_sync(SecretCollection *collection, const SecretSchema *schema,
    GHashTable *attributes, const gchar *label, SecretValue *value, SecretItemCreateFlags flags,
    GCancellable *cancellable, GError **error)
{
    if (rejectMigration) {
        g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_FAILED, "synthetic-fixture-error");
        return nullptr;
    }
    auto *item = __real_secret_item_create_sync(collection, schema, attributes, label, value, flags, cancellable, error);
    migrationCreated = item != nullptr;
    return item;
}
extern "C" GList *__real_secret_service_search_sync(SecretService *, const SecretSchema *, GHashTable *,
    SecretSearchFlags, GCancellable *, GError **);
extern "C" GList *__wrap_secret_service_search_sync(SecretService *service, const SecretSchema *schema,
    GHashTable *attributes, SecretSearchFlags flags, GCancellable *cancellable, GError **error)
{
    if (delaySearch) QThread::msleep(200);
    if (rejectVerification && migrationCreated) return nullptr;
    return __real_secret_service_search_sync(service, schema, attributes, flags, cancellable, error);
}

class CredentialsTests : public QObject {
    Q_OBJECT
    const QString endpoint_ = "https://fixture.invalid/v1/responses";
    QProcess keyring_;
    void writeLegacy(const QString &path, const QString &key, const QString &endpoint)
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        const auto data = QJsonDocument(QJsonObject{{"version", 1}, {"endpoint", endpoint}, {"api_key", key}}).toJson();
        QCOMPARE(file.write(data), data.size());
    }
    void expectLoad(Credentials &credentials, const QString &endpoint, const QString &key, bool success = true)
    {
        QSignalSpy loaded(&credentials, &Credentials::loaded);
        credentials.load(endpoint);
        QCOMPARE(loaded.size(), 1);
        QCOMPARE(loaded.first().at(1).toBool(), success);
        QVERIFY(loaded.first().first().toString() == key);
    }
    void expectSave(Credentials &credentials, const QString &key, const QString &endpoint, bool success = true)
    {
        QSignalSpy saved(&credentials, &Credentials::saved);
        credentials.save(key, endpoint);
        QCOMPARE(saved.size(), 1);
        QCOMPARE(saved.first().first().toBool(), success);
    }
private slots:
    void asynchronousStartupLoadDoesNotBlockEventLoop()
    {
        QTemporaryDir directory;
        Credentials credentials(nullptr, directory.filePath("credentials.json"));
        expectSave(credentials, "synthetic-async", endpoint_);
        QSignalSpy loaded(&credentials, &Credentials::loaded);
        delaySearch = true;
        QElapsedTimer timer;
        timer.start();
        credentials.loadAsync(endpoint_);
        QVERIFY(timer.elapsed() < 150);
        QCOMPARE(loaded.size(), 0);
        QTRY_COMPARE(loaded.size(), 1);
        delaySearch = false;
        QVERIFY(loaded.first().at(1).toBool());
        QVERIFY(loaded.first().first().toString() == QStringLiteral("synthetic-async"));
    }
    void asynchronousLoadCannotOverwriteNewerSave()
    {
        QTemporaryDir directory;
        Credentials credentials(nullptr, directory.filePath("credentials.json"));
        expectSave(credentials, "synthetic-before-save", endpoint_);
        QSignalSpy loaded(&credentials, &Credentials::loaded);
        delaySearch = true;
        credentials.loadAsync(endpoint_);
        expectSave(credentials, "synthetic-after-save", endpoint_);
        QTest::qWait(350);
        delaySearch = false;
        QCOMPARE(loaded.size(), 0);
        expectLoad(credentials, endpoint_, "synthetic-after-save");
    }
    void asynchronousStartupDoesNotMigrateLegacyFile()
    {
        QTemporaryDir directory;
        const auto path = directory.filePath("credentials.json");
        Credentials credentials(nullptr, path);
        expectSave(credentials, {}, {});
        writeLegacy(path, "synthetic-legacy-deferred", endpoint_);
        QSignalSpy loaded(&credentials, &Credentials::loaded);
        credentials.loadAsync(endpoint_);
        QTRY_COMPARE(loaded.size(), 1);
        QVERIFY(!loaded.first().at(1).toBool());
        QCOMPARE(credentials.error(), QStringLiteral("KEYRING_MIGRATION_REQUIRED"));
        QVERIFY(QFile::exists(path));
        expectLoad(credentials, endpoint_, "synthetic-legacy-deferred");
        QVERIFY(!QFile::exists(path));
    }
    void initTestCase()
    {
        QVERIFY(qEnvironmentVariableIsSet("SELECTION_PRIVATE_KEYRING_TEST"));
        auto *bus = QDBusConnection::sessionBus().interface();
        QVERIFY(bus);
        QVERIFY(!bus->isServiceRegistered("org.freedesktop.secrets").value());
        const auto control = qEnvironmentVariable("XDG_RUNTIME_DIR") + "/keyring";
        QVERIFY(QDir().mkpath(control));
        keyring_.start("gnome-keyring-daemon", {"--foreground", "--unlock", "--components=secrets", "--control-directory=" + control});
        QVERIFY(keyring_.waitForStarted());
        keyring_.write("synthetic-fixture-password\n");
        keyring_.closeWriteChannel();
        QTRY_VERIFY_WITH_TIMEOUT(bus->isServiceRegistered("org.freedesktop.secrets").value(), 10000);
    }
    void cleanupTestCase()
    {
        keyring_.terminate();
        if (!keyring_.waitForFinished(5000)) { keyring_.kill(); keyring_.waitForFinished(); }
    }
    void init()
    {
        rejectMigration = false;
        rejectVerification = false;
        migrationCreated = false;
        QTemporaryDir directory;
        Credentials credentials(nullptr, directory.filePath("credentials.json"));
        expectSave(credentials, {}, {});
    }
    void missingConfiguration()
    {
        QTemporaryDir directory;
        Credentials credentials(nullptr, directory.filePath("private/credentials.json"));
        expectLoad(credentials, endpoint_, {});
        QVERIFY(!QFile::exists(directory.filePath("private")));
    }
    void roundTripNeverWritesJsonAndBindsEndpoint()
    {
        QTemporaryDir directory;
        const auto path = directory.filePath("private/credentials.json");
        Credentials credentials(nullptr, path);
        QCOMPARE(credentials.path(), path);
        expectSave(credentials, "synthetic-fixture-key", endpoint_);
        QVERIFY(!QFile::exists(path));
        QVERIFY(!QFile::exists(directory.filePath("private")));
        Credentials reopened(nullptr, path);
        expectLoad(reopened, endpoint_, "synthetic-fixture-key");
        expectLoad(reopened, "https://other.invalid/v1/responses", {});
        expectSave(credentials, "synthetic-replacement", endpoint_);
        expectLoad(reopened, endpoint_, "synthetic-replacement");
        expectSave(credentials, "synthetic-other", "https://other.invalid/v1/responses");
        expectLoad(reopened, endpoint_, "synthetic-replacement");
        expectSave(credentials, {}, {});
        expectSave(credentials, {}, {});
        expectLoad(reopened, endpoint_, {});
        expectLoad(reopened, "https://other.invalid/v1/responses", {});
    }
    void explicitSaveRemovesValidLegacyAfterVerification()
    {
        QTemporaryDir directory;
        const auto path = directory.filePath("credentials.json");
        writeLegacy(path, "synthetic-old", endpoint_);
        Credentials credentials(nullptr, path);
        expectSave(credentials, "synthetic-new", endpoint_);
        QVERIFY(!QFile::exists(path));
        expectLoad(credentials, endpoint_, "synthetic-new");
    }
    void explicitSaveRejectsLegacyEndpointMismatch_data()
    {
        QTest::addColumn<bool>("existingKey");
        QTest::newRow("missing-keyring-entry") << false;
        QTest::newRow("existing-keyring-entry") << true;
    }
    void explicitSaveRejectsLegacyEndpointMismatch()
    {
        QFETCH(bool, existingKey);
        QTemporaryDir directory;
        const auto path = directory.filePath("credentials.json");
        const QString legacyEndpoint = "https://old-fixture.invalid/v1/responses";
        Credentials credentials(nullptr, path);
        Credentials keyringOnly(nullptr, directory.filePath("missing.json"));
        if (existingKey) expectSave(keyringOnly, "synthetic-existing", endpoint_);
        writeLegacy(path, "synthetic-only-legacy", legacyEndpoint);
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto original = file.readAll();
        file.close();
        expectSave(credentials, "synthetic-rejected", endpoint_, false);
        QCOMPARE(credentials.error(), "CONFIG_ENDPOINT_MISMATCH");
        QVERIFY(file.open(QIODevice::ReadOnly));
        QVERIFY(file.readAll() == original);
        expectLoad(keyringOnly, endpoint_, existingKey ? "synthetic-existing" : QString());
        expectLoad(keyringOnly, legacyEndpoint, {});
    }
    void explicitSaveRejectsInvalidLegacyBeforeWriting_data()
    {
        QTest::addColumn<QString>("kind");
        for (const auto &kind : {"directory", "symlink", "malformed", "hardlink", "fifo"})
            QTest::newRow(kind) << QString::fromLatin1(kind);
    }
    void explicitSaveRejectsInvalidLegacyBeforeWriting()
    {
        QFETCH(QString, kind);
        QTemporaryDir directory;
        const auto path = directory.filePath("credentials.json");
        const auto target = directory.filePath("target.json");
        Credentials credentials(nullptr, path);
        Credentials keyringOnly(nullptr, directory.filePath("missing.json"));
        expectSave(keyringOnly, "synthetic-existing", endpoint_);
        if (kind == "directory") QVERIFY(QDir().mkpath(path));
        else if (kind == "fifo") QVERIFY(::mkfifo(QFile::encodeName(path).constData(), 0600) == 0);
        else if (kind == "malformed") {
            QFile file(path);
            QVERIFY(file.open(QIODevice::WriteOnly));
            QCOMPARE(file.write("not json"), qint64(8));
        } else {
            writeLegacy(target, "synthetic-target", endpoint_);
            if (kind == "symlink") QVERIFY(QFile::link(target, path));
            else QVERIFY(::link(QFile::encodeName(target).constData(), QFile::encodeName(path).constData()) == 0);
        }
        expectSave(credentials, "synthetic-rejected", endpoint_, false);
        QCOMPARE(credentials.error(), kind == "malformed" ? "CONFIG_INVALID" : "CONFIG_WRITE_FAILED");
        QVERIFY(QFile::exists(path));
        expectLoad(keyringOnly, endpoint_, "synthetic-existing");
        if (kind == "directory") {
            QVERIFY(QDir().rmdir(path));
            expectSave(credentials, "synthetic-retry", endpoint_);
            expectLoad(credentials, endpoint_, "synthetic-retry");
        }
    }
    void explicitSaveVerificationFailureRetainsLegacy()
    {
        QTemporaryDir directory;
        const auto path = directory.filePath("credentials.json");
        writeLegacy(path, "synthetic-retained", endpoint_);
        Credentials credentials(nullptr, path);
        migrationCreated = true;
        rejectVerification = true;
        expectSave(credentials, "synthetic-new", endpoint_, false);
        QCOMPARE(credentials.error(), "KEYRING_VERIFY_FAILED");
        QVERIFY(QFile::exists(path));
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QVERIFY(QJsonDocument::fromJson(file.readAll()).object().value("api_key").toString() == "synthetic-retained");
        rejectVerification = false;
        migrationCreated = false;
    }
    void migratesOnlyAfterVerifiedKeyringSave()
    {
        QTemporaryDir directory;
        const auto path = directory.filePath("credentials.json");
        writeLegacy(path, "synthetic-legacy", endpoint_);
        Credentials credentials(nullptr, path);
        expectLoad(credentials, endpoint_, "synthetic-legacy");
        QVERIFY(!QFile::exists(path));
        Credentials reopened(nullptr, path);
        expectLoad(reopened, endpoint_, "synthetic-legacy");
    }
    void existingKeyWinsWithoutReadingOrOverwritingLegacy()
    {
        QTemporaryDir directory;
        const auto path = directory.filePath("credentials.json");
        Credentials credentials(nullptr, path);
        expectSave(credentials, "synthetic-existing", endpoint_);
        writeLegacy(path, "synthetic-old", endpoint_);
        expectLoad(credentials, endpoint_, "synthetic-existing");
        QVERIFY(!QFile::exists(path));
        expectLoad(credentials, endpoint_, "synthetic-existing");
        writeLegacy(path, "synthetic-other-old", "https://other.invalid/v1/responses");
        expectLoad(credentials, endpoint_, "synthetic-existing");
        QVERIFY(QFile::exists(path));
        expectSave(credentials, {}, {});
        QVERIFY(!QFile::exists(path));
        expectLoad(credentials, endpoint_, {});
    }
    void migrationFailuresRetainLegacy_data()
    {
        QTest::addColumn<bool>("writeFailure");
        QTest::newRow("write-failure") << true;
        QTest::newRow("verification-failure") << false;
    }
    void migrationFailuresRetainLegacy()
    {
        QFETCH(bool, writeFailure);
        QTemporaryDir directory;
        const auto path = directory.filePath("credentials.json");
        writeLegacy(path, "synthetic-retained", endpoint_);
        Credentials credentials(nullptr, path);
        rejectMigration = writeFailure;
        rejectVerification = !writeFailure;
        expectLoad(credentials, endpoint_, {}, false);
        QVERIFY(QFile::exists(path));
        QCOMPARE(credentials.error(), writeFailure ? "KEYRING_WRITE_FAILED" : "KEYRING_VERIFY_FAILED");
        rejectMigration = false;
        rejectVerification = false;
        expectLoad(credentials, endpoint_, "synthetic-retained");
        expectSave(credentials, {}, {});
        QVERIFY(!QFile::exists(path));
    }
    void endpointMismatchAndInvalidLegacyRemain()
    {
        QTemporaryDir directory;
        const auto path = directory.filePath("credentials.json");
        Credentials credentials(nullptr, path);
        writeLegacy(path, "synthetic-legacy", endpoint_);
        expectLoad(credentials, "https://other.invalid/v1/responses", {}, false);
        QCOMPARE(credentials.error(), "CONFIG_ENDPOINT_MISMATCH");
        QVERIFY(QFile::exists(path));
        for (const auto &data : {QByteArray("not json"), QByteArray(16385, char(32)),
                 QByteArray("{\"version\":1,\"api_key\":\"fixture\\u0000injection\"}")}) {
            QFile file(path);
            QVERIFY(file.open(QIODevice::WriteOnly));
            QCOMPARE(file.write(data), data.size());
            file.close();
            expectLoad(credentials, endpoint_, {}, false);
            QVERIFY(QFile::exists(path));
        }
    }
    void invalidKeysNeverWrite()
    {
        QTemporaryDir directory;
        Credentials credentials(nullptr, directory.filePath("credentials.json"));
        for (const auto &key : {QString("fixture\ninjection"), QString("fixture\rinjection"),
                 QString("  "), QString(8193, 'x'), QString("fixture") + QChar(0) + "injection"}) {
            expectSave(credentials, key, endpoint_, false);
            QCOMPARE(credentials.error(), "CONFIG_INVALID");
            QVERIFY(!QFile::exists(credentials.path()));
        }
        expectLoad(credentials, endpoint_, {});
    }
    void unsafeLegacyIsRejected()
    {
        QTemporaryDir directory;
        const auto target = directory.filePath("target.json");
        const auto path = directory.filePath("credentials.json");
        writeLegacy(target, "synthetic-target", endpoint_);
        QVERIFY(QFile::link(target, path));
        Credentials credentials(nullptr, path);
        expectLoad(credentials, endpoint_, {}, false);
        expectSave(credentials, {}, {}, false);
        QVERIFY(QFile::exists(target));
        QVERIFY(QFile::remove(path));
        QVERIFY(::link(QFile::encodeName(target).constData(), QFile::encodeName(path).constData()) == 0);
        expectLoad(credentials, endpoint_, {}, false);
        QVERIFY(QFile::remove(path));
        QVERIFY(::mkfifo(QFile::encodeName(path).constData(), 0600) == 0);
        expectLoad(credentials, endpoint_, {}, false);
        QVERIFY(QFile::remove(path));
        QVERIFY(QFile::link(directory.path(), directory.filePath("parent-link")));
        Credentials linkedParent(nullptr, directory.filePath("parent-link/target.json"));
        expectLoad(linkedParent, endpoint_, {}, false);
        QVERIFY(QFile::exists(target));
    }
    void serviceUnavailableNeverFallsBack()
    {
        QTemporaryDir directory;
        const auto path = directory.filePath("credentials.json");
        writeLegacy(path, "synthetic-retained", endpoint_);
        QProcess child;
        child.start("dbus-run-session", {"--", QCoreApplication::applicationFilePath(), "--without-service", path});
        QVERIFY(child.waitForFinished(20000));
        QCOMPARE(child.exitCode(), 0);
        QVERIFY(QFile::exists(path));
    }
};

int main(int argc, char **argv)
{
    if (!qEnvironmentVariableIsSet("SELECTION_PRIVATE_KEYRING_TEST")) {
        QTemporaryDir directory;
        if (!directory.isValid()) return 1;
        auto environment = QProcessEnvironment::systemEnvironment();
        for (const auto &entry : {"HOME", "XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME", "XDG_RUNTIME_DIR"}) {
            const auto path = directory.filePath(entry);
            if (!QDir().mkpath(path) || !QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner)) return 1;
            environment.insert(entry, path);
        }
        environment.remove("DBUS_SESSION_BUS_ADDRESS");
        environment.remove("DBUS_SESSION_BUS_PID");
        environment.remove("GNOME_KEYRING_CONTROL");
        environment.insert("SELECTION_PRIVATE_KEYRING_TEST", "1");
        environment.insert("DISPLAY", "");
        environment.insert("WAYLAND_DISPLAY", "");
        QProcess child;
        child.setProcessEnvironment(environment);
        child.setProcessChannelMode(QProcess::ForwardedChannels);
        QStringList arguments{"--", QString::fromLocal8Bit(argv[0])};
        for (int argument = 1; argument < argc; ++argument) arguments.append(QString::fromLocal8Bit(argv[argument]));
        child.start("dbus-run-session", arguments);
        if (!child.waitForStarted() || !child.waitForFinished(120000)) return 1;
        return child.exitStatus() == QProcess::NormalExit ? child.exitCode() : 1;
    }
    QCoreApplication application(argc, argv);
    if (application.arguments().contains("--without-service")) {
        qputenv("DBUS_SESSION_BUS_ADDRESS", "unix:path=/nonexistent-ai-selection-fixture-bus");
        Credentials credentials(nullptr, application.arguments().last());
        QSignalSpy loaded(&credentials, &Credentials::loaded);
        QSignalSpy saved(&credentials, &Credentials::saved);
        credentials.load("https://fixture.invalid/v1/responses");
        credentials.save("synthetic-no-fallback", "https://fixture.invalid/v1/responses");
        if (loaded.size() != 1 || loaded.first().at(1).toBool() || !loaded.first().first().toString().isEmpty()
            || saved.size() != 1 || saved.first().first().toBool() || !QFile::exists(credentials.path())
            || credentials.error() != "KEYRING_UNAVAILABLE") return 1;
        return 0;
    }
    CredentialsTests tests;
    return QTest::qExec(&tests, argc, argv);
}
#include "credentials_tests.moc"
