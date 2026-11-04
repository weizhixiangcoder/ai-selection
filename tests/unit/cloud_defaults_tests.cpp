#include "app/clouddefaults.h"
#include "app/modeldefaults.h"
#include "app/startupdefaults.h"
#include <QTemporaryDir>
#include <QtTest>

using namespace Selection;
class CloudDefaultsTests : public QObject {
    Q_OBJECT
private slots:
    void freshInstallationInitializesReadyDefaults()
    {
        QTemporaryDir directory;
        QSettings settings(directory.filePath("defaults.ini"), QSettings::IniFormat);
        initializeStartupDefaults(settings);
        QCOMPARE(settings.value("capture/enabled").toBool(), true);
        QCOMPARE(settings.value("ai/mode").toString(), QString(DefaultModelMode));
        QCOMPARE(settings.value("cloud/endpoint").toString(), QString(DefaultCloudEndpoint));
        QCOMPARE(settings.value("cloud/model").toString(), QString(DefaultCloudModel));
        QCOMPARE(settings.status(), QSettings::NoError);
        QSettings reopened(settings.fileName(), QSettings::IniFormat);
        QCOMPARE(reopened.value("capture/enabled").toBool(), true);
        QCOMPARE(reopened.value("capture/defaultEnabledInitialized").toBool(), true);
        QCOMPARE(reopened.value("ai/mode").toString(), QString(DefaultModelMode));
        QCOMPARE(reopened.value("cloud/endpoint").toString(), QString(DefaultCloudEndpoint));
        QCOMPARE(reopened.value("cloud/model").toString(), QString(DefaultCloudModel));
        QCOMPARE(reopened.status(), QSettings::NoError);
    }
    void oldDisabledCaptureMigratesOnlyOnce()
    {
        QTemporaryDir directory;
        QSettings settings(directory.filePath("defaults.ini"), QSettings::IniFormat);
        settings.setValue("capture/enabled", false);
        settings.setValue("ai/mode", "local");
        settings.setValue("cloud/endpoint", "https://custom.invalid/v1/responses");
        settings.setValue("cloud/model", "custom-model");
        initializeStartupDefaults(settings);
        QCOMPARE(settings.value("capture/enabled").toBool(), true);
        QCOMPARE(settings.value("ai/mode").toString(), QString("local"));
        QCOMPARE(settings.value("cloud/endpoint").toString(), QString("https://custom.invalid/v1/responses"));
        QCOMPARE(settings.value("cloud/model").toString(), QString("custom-model"));
        settings.setValue("capture/enabled", false);
        settings.sync();
        QSettings reopened(settings.fileName(), QSettings::IniFormat);
        initializeStartupDefaults(reopened);
        QCOMPARE(reopened.value("capture/enabled").toBool(), false);
    }
    void baseline()
    {
        QCOMPARE(QString(DefaultModelMode), QString("cloud"));
        QCOMPARE(QString(DefaultCloudEndpoint), QString("https://sectoken.cqcyht.com/v1/responses"));
        QCOMPARE(QString(DefaultCloudModel), QString("gpt-6.1-sol-pool"));
    }
    void savedOldEndpointIsNotSilentlyMigrated()
    {
        QTemporaryDir directory;
        QSettings settings(directory.filePath("defaults.ini"), QSettings::IniFormat);
        settings.setValue("ai/mode", "local");
        settings.setValue("cloud/endpoint", "https://sectoken.cn/v1/responses");
        settings.setValue("cloud/model", "previous-saved-model");
        initializeStartupDefaults(settings);
        QSettings reopened(settings.fileName(), QSettings::IniFormat);
        QCOMPARE(reopened.value("cloud/endpoint").toString(), QString("https://sectoken.cn/v1/responses"));
        QCOMPARE(reopened.value("ai/mode").toString(), QString("local"));
        QCOMPARE(reopened.value("cloud/model").toString(), QString("previous-saved-model"));
    }
    void diagnosticAndExperimentNeverWriteDefaults()
    {
        QTemporaryDir directory;
        QSettings settings(directory.filePath("defaults.ini"), QSettings::IniFormat);
        for (const bool populated : {false, true}) {
            if (populated) {
                settings.setValue("capture/enabled", false);
                settings.setValue("ai/mode", "local");
                settings.setValue("cloud/endpoint", "https://custom.invalid/v1/responses");
                settings.setValue("cloud/model", "custom-model");
                settings.setValue("capture/defaultEnabledInitialized", true);
                settings.sync();
            }
            QVariantMap before;
            for (const auto &key : settings.allKeys()) before.insert(key, settings.value(key));
            initializeStartupDefaults(settings, true);
            initializeStartupDefaults(settings, false, true);
            QVariantMap after;
            for (const auto &key : settings.allKeys()) after.insert(key, settings.value(key));
            QCOMPARE(after, before);
            QCOMPARE(settings.status(), QSettings::NoError);
        }
    }
    void explicitUserKeyHasPriority()
    {
        QCOMPARE(resolveCloudKey(QUrl(DefaultCloudEndpoint), "user-test", "bundled-test", false), QString("user-test"));
        QCOMPARE(resolveCloudKey(QUrl("https://custom.invalid/v1/responses"), "user-test", "bundled-test", true), QString("user-test"));
    }
    void bundledKeyIsEndpointBound()
    {
        QCOMPARE(resolveCloudKey(QUrl(DefaultCloudEndpoint), {}, "bundled-test", false), QString("bundled-test"));
        for (const auto &endpoint : {"https://sectoken.cn/v1/responses", "https://other.invalid/v1/responses",
                 "http://sectoken.cqcyht.com/v1/responses", "https://sectoken.cqcyht.com/v1/responses?x=1",
                 "https://user@sectoken.cqcyht.com/v1/responses", "https://sectoken.cqcyht.com/v1/responses/",
                 "https://sectoken.cqcyht.com/v1/responses#fragment"})
            QVERIFY(resolveCloudKey(QUrl(endpoint), {}, "bundled-test", false).isEmpty());
    }
    void deletionDisablesFallback()
    {
        QVERIFY(resolveCloudKey(QUrl(DefaultCloudEndpoint), {}, "bundled-test", true).isEmpty());
        QVERIFY(resolveCloudKey(QUrl(DefaultCloudEndpoint), {}, {}, false).isEmpty());
    }
    void genericTestBinaryHasNoBundledCredential()
    {
        QVERIFY(bundledCloudKey().isEmpty());
    }
};
QTEST_GUILESS_MAIN(CloudDefaultsTests)
#include "cloud_defaults_tests.moc"
