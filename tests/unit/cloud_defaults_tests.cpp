#include "app/clouddefaults.h"
#include "app/modeldefaults.h"
#include <QtTest>

using namespace Selection;
class CloudDefaultsTests : public QObject {
    Q_OBJECT
private slots:
    void baseline()
    {
        QCOMPARE(QString(DefaultModelMode), QString("cloud"));
        QCOMPARE(QString(DefaultCloudModel), QString("gpt-6.1-sol-pool"));
    }
    void explicitUserKeyHasPriority()
    {
        QCOMPARE(resolveCloudKey(QUrl(DefaultCloudEndpoint), "user-test", "bundled-test", false), QString("user-test"));
        QCOMPARE(resolveCloudKey(QUrl("https://custom.invalid/v1/responses"), "user-test", "bundled-test", true), QString("user-test"));
    }
    void bundledKeyIsEndpointBound()
    {
        QCOMPARE(resolveCloudKey(QUrl(DefaultCloudEndpoint), {}, "bundled-test", false), QString("bundled-test"));
        for (const auto &endpoint : {"http://sectoken.cn/v1/responses", "https://other.invalid/v1/responses",
                 "https://sectoken.cn/v1/responses?x=1", "https://user@sectoken.cn/v1/responses",
                 "https://sectoken.cn/v1/responses/", "https://sectoken.cn/v1/responses#fragment"})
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
