#include "diagnostics/logging.h"
#include "ai/openaiprovider.h"
#include <QtTest>
#include <QDateTime>
#include <QProcess>
#include <cstring>
#include <thread>
#include <vector>

using namespace Selection;
class SyntheticReply : public QNetworkReply {
public:
    SyntheticReply(const QNetworkRequest &request, int status, QObject *parent) : QNetworkReply(parent)
    {
        setRequest(request);
        setAttribute(QNetworkRequest::HttpStatusCodeAttribute, status);
        open(QIODevice::ReadOnly | QIODevice::Unbuffered);
        body_ = "data: {\"type\":\"response.output_text.delta\",\"delta\":\"synthetic-private-output\"}\n\n"
            "data: {\"type\":\"response.completed\",\"response\":{\"status\":\"completed\",\"output\":[{\"type\":\"message\",\"role\":\"assistant\",\"status\":\"completed\",\"content\":[{\"type\":\"output_text\",\"text\":\"synthetic-private-output\"}]}]}}\n\n";
        if (!status) setError(QNetworkReply::HostNotFoundError, "synthetic-private-network-details");
        QTimer::singleShot(0, this, [this, status] { if (status) emit readyRead(); setFinished(true); emit finished(); });
    }
    void abort() override { setFinished(true); }
    qint64 bytesAvailable() const override { return body_.size() + QNetworkReply::bytesAvailable(); }
protected:
    qint64 readData(char *destination, qint64 maximum) override
    {
        const auto count = qMin(maximum, qint64(body_.size()));
        std::memcpy(destination, body_.constData(), size_t(count));
        body_.remove(0, count);
        return count;
    }
private:
    QByteArray body_;
};
class SyntheticTransport : public QNetworkAccessManager {
public:
    int status = 200;
protected:
    QNetworkReply *createRequest(Operation, const QNetworkRequest &request, QIODevice *) override
    { return new SyntheticReply(request, status, this); }
};
class LoggingTests : public QObject {
    Q_OBJECT
private slots:
    void selectionTimelineMetadata()
    {
        const auto first = QJsonDocument::fromJson(Log::encode(Log::Level::Debug, "capture.x11.release", {
            {"monotonic_ms", -1}, {"x11_timestamp", 4294967295.0},
            {"selection_timestamp", 1234}, {"observed_ms", 5678},
            {"text", "synthetic-private-text"}, {"window", 123}, {"key", "synthetic-private-key"}})).object();
        QVERIFY(first.value("monotonic_ms").isDouble());
        QVERIFY(first.value("monotonic_ms").toInteger() >= 0);
        QCOMPARE(first.value("x11_timestamp").toInteger(), qint64(4294967295LL));
        QCOMPARE(first.value("selection_timestamp").toInteger(), qint64(1234));
        QCOMPARE(first.value("observed_ms").toInteger(), qint64(5678));
        QVERIFY(!first.contains("text"));
        QVERIFY(!first.contains("window"));
        QVERIFY(!first.contains("key"));
        const auto second = QJsonDocument::fromJson(Log::encode(Log::Level::Debug, "capture.primary.owner", {
            {"x11_timestamp", "synthetic-private-time"}, {"selection_timestamp", "synthetic-private-time"},
            {"observed_ms", "synthetic-private-time"}})).object();
        QVERIFY(second.value("monotonic_ms").toInteger() >= first.value("monotonic_ms").toInteger());
        QVERIFY(!second.contains("x11_timestamp"));
        QVERIFY(!second.contains("selection_timestamp"));
        QVERIFY(!second.contains("observed_ms"));
    }
    void writebackTargetDiagnostics()
    {
        const auto record = QJsonDocument::fromJson(Log::encode(Log::Level::Debug, "writeback.target.check", {
            {"compatibility_route", true}, {"wps_writer_match", true}, {"read_only", true},
            {"fcitx_enabled", true}, {"embedded", true}, {"blocked", true},
            {"code", "WRITER_ROUTE_INVALID"}, {"text", "synthetic-private-text"},
            {"api_key", "synthetic-private-key"}})).object();
        QVERIFY(record.value("compatibility_route").toBool());
        QVERIFY(record.value("wps_writer_match").toBool());
        QVERIFY(record.value("read_only").toBool());
        QVERIFY(record.value("fcitx_enabled").toBool());
        QVERIFY(record.value("embedded").toBool());
        QVERIFY(record.value("blocked").toBool());
        QCOMPARE(record.value("code").toString(), "WRITER_ROUTE_INVALID");
        QVERIFY(!record.contains("text"));
        QVERIFY(!record.contains("api_key"));
        const auto commit = QJsonDocument::fromJson(Log::encode(Log::Level::Debug, "writeback.commit.check", {
            {"compatibility_route", true}, {"session_match", true}, {"selection_match", false},
            {"source_alive", true}, {"text_valid", true}, {"code", "SELECTION_MISMATCH"},
            {"text", "synthetic-private-text"}})).object();
        QVERIFY(commit.value("session_match").toBool());
        QVERIFY(!commit.value("selection_match").toBool());
        QVERIFY(commit.value("source_alive").toBool());
        QVERIFY(commit.value("text_valid").toBool());
        QCOMPARE(commit.value("code").toString(), "SELECTION_MISMATCH");
        QVERIFY(!commit.contains("text"));
    }
    void writebackFocusDiagnostics()
    {
        for (const auto *stage : {"HOST_ACTIVE_WAIT", "ORIGINAL_IC_WAIT", "BRIDGE_CHECK_WAIT", "CHECK_DEADLINE", "COMMIT_DISPATCHED"}) {
            const auto bytes = Log::encode(Log::Level::Debug, "writeback.focus.final", {{"code", stage}, {"elapsed_ms", 1500},
                {"text", "synthetic-private-text"}, {"token", "synthetic-private-token"},
                {"window", 123}, {"path", "synthetic-private-path"}, {"api_key", "synthetic-private-key"}});
            const auto record = QJsonDocument::fromJson(bytes).object();
            QCOMPARE(record.value("code").toString(), QString::fromLatin1(stage));
            QCOMPARE(record.value("elapsed_ms").toInt(), 1500);
            QVERIFY(!bytes.contains("synthetic-private"));
            QVERIFY(!record.contains("window"));
        }
    }
    void levels()
    {
        QCOMPARE(Log::level(), Log::Level::Off);
        for (const auto &name : {"off", "error", "info", "debug"}) {
            Log::Level parsed;
            QVERIFY(Log::parseLevel(name, parsed));
            QCOMPARE(Log::levelName(parsed), QString(name));
        }
        Log::Level parsed = Log::Level::Info;
        QVERIFY(!Log::parseLevel("verbose", parsed));
        QVERIFY(!Log::parseLevel("DEBUG", parsed));
        QCOMPARE(parsed, Log::Level::Info);
    }
    void privacyAndMetadata()
    {
        const auto bytes = Log::encode(Log::Level::Error, "settings.save.rejected", {
            {"api_key", "synthetic-private-key"}, {"text", "synthetic-private-text"},
            {"question", "synthetic-private-question"}, {"output", "synthetic-private-output"},
            {"url", "https://synthetic-private.invalid"}, {"model", "synthetic-private-model"},
            {"pid", 0}, {"component", "override"}, {"timestamp", "override"},
            {"code", "ENDPOINT_RESPONSES_REQUIRED"}, {"http_status", 401}, {"success", false},
            {"mode", "cloud"}, {"method", "primary"}, {"elapsed_ms", "synthetic-private-time"}});
        QVERIFY(!bytes.contains("synthetic-private"));
        QVERIFY(bytes.endsWith('\n'));
        const auto record = QJsonDocument::fromJson(bytes).object();
        QCOMPARE(record.value("pid").toInteger(), QCoreApplication::applicationPid());
        QCOMPARE(record.value("component").toString(), "app");
        QVERIFY(QDateTime::fromString(record.value("timestamp").toString(), Qt::ISODateWithMs).isValid());
        QCOMPARE(record.value("code").toString(), "ENDPOINT_RESPONSES_REQUIRED");
        QCOMPARE(record.value("http_status").toInt(), 401);
        QCOMPARE(record.value("method").toString(), "primary");
        QCOMPARE(QJsonDocument::fromJson(Log::encode(Log::Level::Debug, "capture.ready", {{"method", "primary-compat"}}))
            .object().value("method").toString(), "primary-compat");
        QVERIFY(!record.contains("elapsed_ms"));
        const auto injection = Log::encode(Log::Level::Error, "bad\nevent", {{"code", "SECRET\nINJECT"}, {"mode", "synthetic-private"}, {"method", "synthetic-private"}});
        const auto invalid = QJsonDocument::fromJson(injection).object();
        QCOMPARE(invalid.value("event").toString(), "invalid_event");
        QCOMPARE(invalid.value("code").toString(), "REDACTED");
        QVERIFY(!invalid.contains("mode"));
        QVERIFY(!invalid.contains("method"));
        QCOMPARE(injection.count('\n'), 1);
        const auto trailing = QJsonDocument::fromJson(Log::encode(Log::Level::Error, "bad.event\n", {{"code", "SECRET\n"}})).object();
        QCOMPARE(trailing.value("event").toString(), "invalid_event");
        QCOMPARE(trailing.value("code").toString(), "REDACTED");
    }
    void threshold_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<int>("expected");
        QTest::newRow("default") << QString("default") << 0;
        QTest::newRow("off") << QString("off") << 0;
        QTest::newRow("error") << QString("error") << 1;
        QTest::newRow("info") << QString("info") << 2;
        QTest::newRow("debug") << QString("debug") << 3;
    }
    void threshold()
    {
        QFETCH(QString, name);
        QFETCH(int, expected);
        QProcess process;
        process.start(QCoreApplication::applicationFilePath(), {"--logging-fixture", name});
        QVERIFY(process.waitForFinished(5000));
        QCOMPARE(process.exitCode(), 0);
        const auto output = process.readAllStandardError();
        QCOMPARE(output.count('\n'), expected);
        for (const auto &line : output.split('\n')) {
            if (line.isEmpty()) continue;
            QVERIFY(QJsonDocument::fromJson(line).isObject());
        }
    }
    void concurrentRecords()
    {
        QProcess process;
        process.start(QCoreApplication::applicationFilePath(), {"--thread-fixture"});
        QVERIFY(process.waitForFinished(5000));
        QCOMPARE(process.exitCode(), 0);
        const auto output = process.readAllStandardError();
        QCOMPARE(output.count('\n'), 200);
        QSet<qint64> identifiers;
        for (const auto &line : output.split('\n')) {
            if (line.isEmpty()) continue;
            const auto record = QJsonDocument::fromJson(line).object();
            QCOMPARE(record.value("event").toString(), "test.concurrent");
            identifiers.insert(record.value("request_id").toInteger());
        }
        QCOMPARE(identifiers.size(), 200);
    }
    void providerLifecycle()
    {
        QProcess process;
        process.start(QCoreApplication::applicationFilePath(), {"--provider-fixture"});
        QVERIFY(process.waitForFinished(5000));
        QCOMPARE(process.exitCode(), 0);
        const auto output = process.readAllStandardError();
        QVERIFY(!output.contains("synthetic-private"));
        QHash<qint64, int> terminals;
        int completed = 0;
        int cancelled = 0;
        int failed = 0;
        for (const auto &line : output.split('\n')) {
            if (line.isEmpty()) continue;
            const auto record = QJsonDocument::fromJson(line).object();
            const auto event = record.value("event").toString();
            const auto identifier = record.value("request_id").toInteger();
            QVERIFY(identifier > 0);
            if (event == "model.request.completed") { ++completed; ++terminals[identifier]; }
            if (event == "model.request.cancelled") { ++cancelled; ++terminals[identifier]; }
            if (event == "model.request.failed") {
                ++failed; ++terminals[identifier];
                if (record.value("http_status").toInt() == 401) {
                    QCOMPARE(record.value("code").toString(), "AUTH_FAILED");
                    QCOMPARE(record.value("network_error").toInt(), 0);
                } else {
                    QCOMPARE(record.value("http_status").toInt(), 0);
                    QCOMPARE(record.value("code").toString(), "CLOUD_UNAVAILABLE");
                    QCOMPARE(record.value("network_error").toInt(), int(QNetworkReply::HostNotFoundError));
                }
            }
        }
        QCOMPARE(completed, 1);
        QCOMPARE(cancelled, 1);
        QCOMPARE(failed, 2);
        QCOMPARE(terminals.size(), 4);
        for (const auto count : terminals) QCOMPARE(count, 1);
    }
};
int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    const auto arguments = application.arguments();
    if (arguments.contains("--logging-fixture")) {
        Log::Level requested;
        if (Log::parseLevel(arguments.last(), requested)) Log::setLevel(requested);
        Log::write(Log::Level::Off, "test.off");
        Log::write(Log::Level::Error, "test.error");
        Log::write(Log::Level::Info, "test.info");
        Log::write(Log::Level::Debug, "test.debug");
        return 0;
    }
    if (arguments.contains("--thread-fixture")) {
        Log::setLevel(Log::Level::Debug);
        std::vector<std::thread> workers;
        for (int worker = 0; worker < 4; ++worker) workers.emplace_back([] {
            for (int record = 0; record < 50; ++record)
                Log::write(Log::Level::Info, "test.concurrent", {{"request_id", Log::nextRequestId()}});
        });
        for (auto &worker : workers) worker.join();
        return 0;
    }
    if (arguments.contains("--provider-fixture")) {
        Log::setLevel(Log::Level::Debug);
        SyntheticTransport transport;
        OpenAIProvider provider(nullptr, &transport);
        QSignalSpy completed(&provider, &OpenAIProvider::completed);
        QSignalSpy failed(&provider, &OpenAIProvider::failed);
        const auto start = [&] { provider.start(QUrl("https://synthetic-private.invalid/responses"),
            "synthetic-private-model", "synthetic-private-key", {QJsonObject{{"role", "user"}, {"content", "synthetic-private-question"}}}); };
        start();
        if (!completed.wait(1000)) return 1;
        transport.status = 401;
        start();
        if (!failed.wait(1000)) return 2;
        start();
        provider.cancel();
        provider.cancel();
        transport.status = 0;
        start();
        if (!failed.wait(1000)) return 3;
        return 0;
    }
    LoggingTests tests;
    return QTest::qExec(&tests, argc, argv);
}
#include "logging_tests.moc"
