#include "app/credentials.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>
#include <sys/stat.h>
#include <unistd.h>

using Selection::Credentials;

class CredentialsTests : public QObject {
    Q_OBJECT
    const QString endpoint_ = "https://example.invalid/v1/responses";
    void expectSave(Credentials &credentials, const QString &key, const QString &endpoint, bool success = true)
    {
        QSignalSpy saved(&credentials, &Credentials::saved);
        credentials.save(key, endpoint);
        QCOMPARE(saved.size(), 1);
        QCOMPARE(saved.first().first().toBool(), success);
    }
    void expectLoad(Credentials &credentials, const QString &endpoint, const QString &key, bool success = true)
    {
        QSignalSpy loaded(&credentials, &Credentials::loaded);
        credentials.load(endpoint);
        QCOMPARE(loaded.size(), 1);
        QCOMPARE(loaded.first().at(1).toBool(), success);
        QVERIFY(loaded.first().first().toString() == key);
    }
    void writeJson(const QString &path, const QByteArray &data)
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(data), data.size());
    }
private slots:
    void missingConfigurationDoesNotCreateDirectories()
    {
        QTemporaryDir directory;
        Credentials credentials(nullptr, directory.filePath("missing/credentials.json"));
        expectLoad(credentials, endpoint_, {});
        QVERIFY(!QFile::exists(directory.filePath("missing")));
        expectSave(credentials, {}, endpoint_);
        QVERIFY(!QFile::exists(directory.filePath("missing")));
    }
    void roundTripWritesOriginalJsonFormatAndPrivatePermissions()
    {
        QTemporaryDir directory;
        const auto path = directory.filePath("app/credentials.json");
        Credentials credentials(nullptr, path);
        expectSave(credentials, "synthetic-key", endpoint_);
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto record = QJsonDocument::fromJson(file.readAll()).object();
        QCOMPARE(record.value("version").toInt(), 1);
        QCOMPARE(record.value("endpoint").toString(), endpoint_);
        QVERIFY(record.value("api_key").toString() == QStringLiteral("synthetic-key"));
        struct stat metadata {};
        QCOMPARE(::stat(QFile::encodeName(path).constData(), &metadata), 0);
        QCOMPARE(metadata.st_mode & 0777, mode_t(0600));
        QCOMPARE(::stat(QFile::encodeName(directory.filePath("app")).constData(), &metadata), 0);
        QCOMPARE(metadata.st_mode & 0777, mode_t(0700));
        Credentials reopened(nullptr, path);
        expectLoad(reopened, endpoint_, "synthetic-key");
        expectLoad(reopened, endpoint_ + "/other", {}, false);
        QCOMPARE(reopened.error(), QStringLiteral("CONFIG_ENDPOINT_MISMATCH"));
        expectSave(reopened, "synthetic-new", endpoint_ + "/other");
        expectLoad(reopened, endpoint_ + "/other", "synthetic-new");
        expectSave(reopened, {}, endpoint_ + "/other");
        QVERIFY(!QFile::exists(path));
        expectSave(reopened, {}, endpoint_);
    }
    void existingVersionOneFileLoadsWithoutMigration()
    {
        QTemporaryDir directory;
        const auto path = directory.filePath("credentials.json");
        writeJson(path, QJsonDocument(QJsonObject{{"version", 1}, {"endpoint", endpoint_},
            {"api_key", "synthetic-old"}}).toJson());
        Credentials credentials(nullptr, path);
        expectLoad(credentials, endpoint_, "synthetic-old");
        QVERIFY(QFile::exists(path));
    }
    void legacyPermissionsAreRestrictedOnLoad()
    {
        QTemporaryDir directory;
        const auto path = directory.filePath("credentials.json");
        writeJson(path, QJsonDocument(QJsonObject{{"version", 1}, {"endpoint", endpoint_},
            {"api_key", "synthetic-permissions"}}).toJson());
        QCOMPARE(::chmod(QFile::encodeName(directory.path()).constData(), 0755), 0);
        QCOMPARE(::chmod(QFile::encodeName(path).constData(), 0644), 0);
        Credentials credentials(nullptr, path);
        expectLoad(credentials, endpoint_, "synthetic-permissions");
        struct stat metadata {};
        QCOMPARE(::stat(QFile::encodeName(path).constData(), &metadata), 0);
        QCOMPARE(metadata.st_mode & 0777, mode_t(0600));
        QCOMPARE(::stat(QFile::encodeName(directory.path()).constData(), &metadata), 0);
        QCOMPARE(metadata.st_mode & 0777, mode_t(0700));
    }
    void asynchronousStartupLoadsJsonAndDoesNotBlock()
    {
        QTemporaryDir directory;
        Credentials credentials(nullptr, directory.filePath("credentials.json"));
        expectSave(credentials, "synthetic-async", endpoint_);
        QSignalSpy loaded(&credentials, &Credentials::loaded);
        credentials.loadAsync(endpoint_);
        QCOMPARE(loaded.size(), 0);
        QTRY_COMPARE(loaded.size(), 1);
        QVERIFY(loaded.first().at(1).toBool());
        QVERIFY(loaded.first().first().toString() == QStringLiteral("synthetic-async"));
    }
    void asynchronousLoadCannotOverwriteNewerSave()
    {
        QTemporaryDir directory;
        Credentials credentials(nullptr, directory.filePath("credentials.json"));
        expectSave(credentials, "synthetic-before", endpoint_);
        QSignalSpy loaded(&credentials, &Credentials::loaded);
        credentials.loadAsync(endpoint_);
        expectSave(credentials, "synthetic-after", endpoint_);
        QTest::qWait(200);
        QCOMPARE(loaded.size(), 0);
        expectLoad(credentials, endpoint_, "synthetic-after");
    }
    void invalidKeysNeverReplaceSavedData_data()
    {
        QTest::addColumn<QString>("key");
        QTest::newRow("blank") << QStringLiteral("   ");
        QTest::newRow("newline") << QStringLiteral("synthetic\nkey");
        QTest::newRow("carriage-return") << QStringLiteral("synthetic\rkey");
        QTest::newRow("nul") << QStringLiteral("synthetic") + QChar(0);
        QTest::newRow("too-long") << QString(8193, 'a');
        QTest::newRow("oversized-utf8") << QString(8192, QChar(0x4e2d));
    }
    void invalidKeysNeverReplaceSavedData()
    {
        QFETCH(QString, key);
        QTemporaryDir directory;
        Credentials credentials(nullptr, directory.filePath("credentials.json"));
        expectSave(credentials, "synthetic-preserved", endpoint_);
        expectSave(credentials, key, endpoint_, false);
        expectLoad(credentials, endpoint_, "synthetic-preserved");
        expectSave(credentials, "synthetic", {}, false);
        expectSave(credentials, "synthetic", endpoint_ + QChar(0), false);
        expectLoad(credentials, endpoint_, "synthetic-preserved");
    }
    void malformedConfigurationRejected_data()
    {
        QTest::addColumn<QByteArray>("data");
        QTest::newRow("syntax") << QByteArray("not-json");
        QTest::newRow("array") << QByteArray("[]");
        QTest::newRow("version") << QByteArray("{\"version\":2,\"endpoint\":\"x\",\"api_key\":\"synthetic\"}");
        QTest::newRow("no-key") << QByteArray("{\"version\":1,\"endpoint\":\"x\"}");
        QTest::newRow("bad-endpoint") << QByteArray("{\"version\":1,\"endpoint\":1,\"api_key\":\"synthetic\"}");
        QTest::newRow("too-large") << QByteArray(16385, ' ');
    }
    void malformedConfigurationRejected()
    {
        QFETCH(QByteArray, data);
        QTemporaryDir directory;
        const auto path = directory.filePath("credentials.json");
        writeJson(path, data);
        Credentials credentials(nullptr, path);
        expectLoad(credentials, endpoint_, {}, false);
        QVERIFY(QFile::exists(path));
    }
    void unsafePathsRejected_data()
    {
        QTest::addColumn<QString>("kind");
        for (const auto &kind : {"symlink", "hardlink", "fifo", "directory", "parent-symlink", "writable-parent"})
            QTest::newRow(kind) << QString::fromLatin1(kind);
    }
    void unsafePathsRejected()
    {
        QFETCH(QString, kind);
        QTemporaryDir directory;
        const auto target = directory.filePath("target");
        const auto path = directory.filePath("credentials.json");
        writeJson(target, "synthetic-original");
        if (kind == "symlink") QVERIFY(QFile::link(target, path));
        if (kind == "hardlink") QCOMPARE(::link(QFile::encodeName(target).constData(), QFile::encodeName(path).constData()), 0);
        if (kind == "fifo") QCOMPARE(::mkfifo(QFile::encodeName(path).constData(), 0600), 0);
        if (kind == "directory") QVERIFY(QDir().mkdir(path));
        if (kind == "parent-symlink") {
            QVERIFY(QFile::link(directory.path(), path));
        }
        if (kind == "writable-parent") QCOMPARE(::chmod(QFile::encodeName(directory.path()).constData(), 0777), 0);
        Credentials credentials(nullptr, kind == "parent-symlink" ? path + "/key.json" : path);
        expectLoad(credentials, endpoint_, {}, false);
        expectSave(credentials, "synthetic-new", endpoint_, false);
        expectSave(credentials, {}, endpoint_, false);
        QFile file(target);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QVERIFY(file.readAll() == QByteArray("synthetic-original"));
    }
    void atomicReplacementLeavesNoTemporaryFiles()
    {
        QTemporaryDir directory;
        Credentials credentials(nullptr, directory.filePath("credentials.json"));
        expectSave(credentials, "synthetic-one", endpoint_);
        expectSave(credentials, "synthetic-two", endpoint_);
        expectLoad(credentials, endpoint_, "synthetic-two");
        QCOMPARE(QDir(directory.path()).entryList(QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot),
            QStringList{"credentials.json"});
    }
};

int main(int argc, char **argv)
{
    qputenv("DBUS_SESSION_BUS_ADDRESS", "unix:path=/nonexistent-ai-selection-test-bus");
    QCoreApplication application(argc, argv);
    CredentialsTests tests;
    return QTest::qExec(&tests, argc, argv);
}
#include "credentials_tests.moc"
