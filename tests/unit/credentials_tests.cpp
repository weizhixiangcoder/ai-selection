#include "app/credentials.h"
#include <QtTest>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <sys/stat.h>

using namespace Selection;
class CredentialsTests : public QObject {
    Q_OBJECT
private slots:
    void missingConfiguration()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        Credentials credentials(nullptr, directory.filePath("private/credentials.json"));
        QSignalSpy loaded(&credentials, &Credentials::loaded);
        credentials.load("https://fixture.invalid/v1/responses");
        QCOMPARE(loaded.size(), 1);
        QVERIFY(loaded.first().at(1).toBool());
        QVERIFY(loaded.first().first().toString().isEmpty());
    }
    void roundTripPermissionsAndDeletion()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto path = directory.filePath("private/credentials.json");
        const QString endpoint = "https://fixture.invalid/v1/responses";
        Credentials credentials(nullptr, path);
        QSignalSpy saved(&credentials, &Credentials::saved);
        QSignalSpy loaded(&credentials, &Credentials::loaded);
        credentials.save("synthetic-fixture-key", endpoint);
        QCOMPARE(saved.size(), 1);
        QVERIFY(saved.first().first().toBool());
        struct stat metadata {};
        QVERIFY(stat(QFile::encodeName(path).constData(), &metadata) == 0);
        QCOMPARE(metadata.st_mode & 0777, 0600u);
        QVERIFY(stat(QFile::encodeName(directory.filePath("private")).constData(), &metadata) == 0);
        QCOMPARE(metadata.st_mode & 0777, 0700u);
        Credentials reopened(nullptr, path);
        QSignalSpy reloaded(&reopened, &Credentials::loaded);
        reopened.load(endpoint);
        QVERIFY(reloaded.first().at(1).toBool());
        QVERIFY(reloaded.first().first().toString() == "synthetic-fixture-key");
        credentials.load("https://other.invalid/v1/responses");
        QVERIFY(!loaded.last().at(1).toBool());
        QVERIFY(loaded.last().first().toString().isEmpty());
        QCOMPARE(credentials.error(), "CONFIG_ENDPOINT_MISMATCH");
        credentials.save("replacement-fixture", endpoint);
        QVERIFY(saved.last().first().toBool());
        credentials.save({}, {});
        QVERIFY(saved.last().first().toBool());
        QVERIFY(!QFile::exists(path));
    }
    void malformedAndOversizedFiles()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto path = directory.filePath("credentials.json");
        Credentials credentials(nullptr, path);
        QSignalSpy loaded(&credentials, &Credentials::loaded);
        for (const auto &data : {QByteArray("not json"), QByteArray(16385, char(32))}) {
            QFile file(path);
            QVERIFY(file.open(QIODevice::WriteOnly));
            QCOMPARE(file.write(data), data.size());
            file.close();
            credentials.load("https://fixture.invalid/v1/responses");
            QVERIFY(!loaded.last().at(1).toBool());
            QVERIFY(loaded.last().first().toString().isEmpty());
        }
    }
    void writeFailureAndInvalidKey()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        QFile blocker(directory.filePath("blocker"));
        QVERIFY(blocker.open(QIODevice::WriteOnly));
        blocker.close();
        Credentials blocked(nullptr, blocker.fileName() + "/credentials.json");
        QSignalSpy failed(&blocked, &Credentials::saved);
        blocked.save("synthetic-fixture", "https://fixture.invalid/v1/responses");
        QVERIFY(!failed.first().first().toBool());
        QCOMPARE(blocked.error(), "CONFIG_WRITE_FAILED");
        Credentials invalid(nullptr, directory.filePath("private/credentials.json"));
        QSignalSpy saved(&invalid, &Credentials::saved);
        invalid.save("fixture\ninjection", "https://fixture.invalid/v1/responses");
        QVERIFY(!saved.first().first().toBool());
        QVERIFY(!QFile::exists(invalid.path()));
    }
    void symlinkIsRejected()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        QFile target(directory.filePath("target.json"));
        QVERIFY(target.open(QIODevice::WriteOnly));
        target.write("unchanged fixture");
        target.close();
        const auto path = directory.filePath("private/credentials.json");
        QVERIFY(QDir().mkpath(directory.filePath("private")));
        QVERIFY(QFile::link(target.fileName(), path));
        Credentials credentials(nullptr, path);
        QSignalSpy loaded(&credentials, &Credentials::loaded);
        QSignalSpy saved(&credentials, &Credentials::saved);
        credentials.load("https://fixture.invalid/v1/responses");
        QVERIFY(!loaded.first().at(1).toBool());
        credentials.save("synthetic-fixture", "https://fixture.invalid/v1/responses");
        QVERIFY(!saved.last().first().toBool());
        credentials.save({}, {});
        QVERIFY(!saved.last().first().toBool());
        QVERIFY(target.open(QIODevice::ReadOnly));
        QVERIFY(target.readAll() == "unchanged fixture");
    }
};
QTEST_GUILESS_MAIN(CredentialsTests)
#include "credentials_tests.moc"
