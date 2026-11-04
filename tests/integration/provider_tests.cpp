#include "ai/ollamaprovider.h"
#include "ai/openaiprovider.h"
#include "diagnostics/logging.h"
#include <QtTest>
#include <QTcpServer>
#include <QTcpSocket>
#include <QProcess>
#include <QMap>
#include <cstring>
#include <deque>

using namespace Selection;
class FakeReply : public QNetworkReply {
public:
    FakeReply(const QNetworkRequest &request, int status, QNetworkReply::NetworkError error,
        QByteArray body, QObject *parent)
        : QNetworkReply(parent), status_(status), networkError_(error), body_(std::move(body))
    {
        setRequest(request);
        setUrl(request.url());
        if (status_ > 0) setAttribute(QNetworkRequest::HttpStatusCodeAttribute, status_);
        open(QIODevice::ReadOnly | QIODevice::Unbuffered);
    }
    void abort() override
    {
        aborted_ = true;
        setError(QNetworkReply::OperationCanceledError, "cancelled");
        setFinished(true);
    }
    void deliver(bool ignoreAbort = false)
    {
        if (aborted_ && !ignoreAbort) return;
        if (networkError_ != QNetworkReply::NoError) setError(networkError_, "synthetic-private-network-details");
        if (status_ > 0) emit metaDataChanged();
        if (!body_.isEmpty()) emit readyRead();
        setFinished(true);
        emit finished();
    }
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
    int status_ = 0;
    QNetworkReply::NetworkError networkError_ = QNetworkReply::NoError;
    QByteArray body_;
    bool aborted_ = false;
};
class FakeNetwork : public QNetworkAccessManager {
public:
    struct Response {
        int status = 200;
        QNetworkReply::NetworkError error = QNetworkReply::NoError;
        QByteArray body;
    };
    std::deque<Response> responses;
    QList<FakeReply *> replies;
protected:
    QNetworkReply *createRequest(Operation, const QNetworkRequest &request, QIODevice *) override
    {
        const auto response = responses.empty() ? Response{} : responses.front();
        if (!responses.empty()) responses.pop_front();
        auto *reply = new FakeReply(request, response.status, response.error, response.body, this);
        replies.append(reply);
        return reply;
    }
};
static QByteArray completedStream(const QByteArray &text)
{
    return "data: {\"type\":\"response.output_text.delta\",\"delta\":\"" + text + "\"}\n\n"
        "data: {\"type\":\"response.completed\",\"response\":{\"status\":\"completed\",\"output\":[{\"type\":\"message\",\"role\":\"assistant\",\"status\":\"completed\",\"content\":[{\"type\":\"output_text\",\"text\":\"" + text + "\"}]}]}}\n\n";
}
static QStringList phases(const QSignalSpy &spy)
{
    QStringList result;
    for (const auto &arguments : spy) result.append(arguments.at(0).toString());
    return result;
}
static void cloudPhaseLogFixture()
{
    Log::setLevel(Log::Level::Info);
    FakeNetwork network;
    network.responses = {{200, QNetworkReply::NoError, completedStream("synthetic-private-output")},
        {401, QNetworkReply::AuthenticationRequiredError, "synthetic-private-response"},
        {0, QNetworkReply::HostNotFoundError, {}},
        {200, QNetworkReply::NoError, "data: synthetic-private-body\n\n"}};
    OpenAIProvider provider(nullptr, &network);
    const auto start = [&] {
        provider.start(QUrl("https://synthetic-private.invalid/v1/responses"), "synthetic-private-model",
            "synthetic-private-key", {QJsonObject{{"role", "user"}, {"content", "synthetic-private-input"}}});
    };
    for (int attempt = 0; attempt < 4; ++attempt) {
        start();
        network.replies.last()->deliver();
    }
    provider.start(QUrl("http://synthetic-private.invalid/v1/responses"), "synthetic-private-model", "synthetic-private-key", {});
    start();
    provider.cancel();
}
class ProviderTests : public QObject {
    Q_OBJECT
private slots:
    void localHttpStream()
    {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        QByteArray captured;
        connect(&server, &QTcpServer::newConnection, &server, [&] {
            auto *socket = server.nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, socket, [&, socket] {
                captured += socket->readAll();
                if (!captured.contains("\r\n\r\n") || !captured.contains("\"stream\":true")) return;
                socket->disconnect(&server);
                const auto body = QByteArray("{\"message\":{\"content\":\"safe fixture\"},\"done\":false}\n{\"done\":true,\"done_reason\":\"stop\"}\n");
                socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/x-ndjson\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body);
                socket->disconnectFromHost();
            });
        });
        OllamaProvider provider;
        QSignalSpy complete(&provider, &OllamaProvider::completed);
        QSignalSpy failed(&provider, &OllamaProvider::failed);
        provider.start(QUrl(QString("http://127.0.0.1:%1/api/chat").arg(server.serverPort())), "fixture-model", {});
        QTRY_COMPARE_WITH_TIMEOUT(complete.size(), 1, 5000);
        QCOMPARE(failed.size(), 0);
        QCOMPARE(complete.first().first().toString(), "safe fixture");
        QVERIFY(captured.contains("POST /api/chat"));
    }
    void cancellationDoesNotComplete()
    {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        OllamaProvider provider;
        QSignalSpy complete(&provider, &OllamaProvider::completed);
        QSignalSpy failed(&provider, &OllamaProvider::failed);
        provider.start(QUrl(QString("http://127.0.0.1:%1/api/chat").arg(server.serverPort())), "fixture-model", {});
        QTRY_VERIFY(server.hasPendingConnections());
        provider.cancel();
        QTest::qWait(100);
        QCOMPARE(complete.size(), 0);
        QCOMPARE(failed.size(), 0);
    }
    void remoteAddressRejected()
    {
        OllamaProvider provider;
        QSignalSpy failed(&provider, &OllamaProvider::failed);
        provider.start(QUrl("http://example.com/api/chat"), "fixture-model", {});
        QCOMPARE(failed.size(), 1);
        QCOMPARE(failed.first().first().toString(), "CONFIG_INVALID");
    }
    void redirectIsNotFollowed()
    {
        QTcpServer origin;
        QTcpServer target;
        QVERIFY(origin.listen(QHostAddress::LocalHost));
        QVERIFY(target.listen(QHostAddress::LocalHost));
        connect(&origin, &QTcpServer::newConnection, &origin, [&] {
            auto *socket = origin.nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, socket, [socket, &target] {
                socket->readAll();
                socket->write("HTTP/1.1 302 Found\r\nLocation: http://127.0.0.1:" + QByteArray::number(target.serverPort())
                    + "/api/chat\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
                socket->disconnectFromHost();
            });
        });
        OllamaProvider provider;
        QSignalSpy completed(&provider, &OllamaProvider::completed);
        QSignalSpy failed(&provider, &OllamaProvider::failed);
        provider.start(QUrl(QString("http://127.0.0.1:%1/api/chat").arg(origin.serverPort())), "fixture-model", {});
        QTRY_COMPARE(failed.size(), 1);
        QCOMPARE(failed.first().first().toString(), "HTTP_ERROR");
        QTest::qWait(50);
        QVERIFY(!target.hasPendingConnections());
        QVERIFY(completed.isEmpty());
    }
    void cancelledReplyCannotReplaceNewRequest()
    {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        OllamaProvider provider;
        QSignalSpy complete(&provider, &OllamaProvider::completed);
        QSignalSpy failed(&provider, &OllamaProvider::failed);
        const auto endpoint = QUrl(QString("http://127.0.0.1:%1/api/chat").arg(server.serverPort()));
        provider.start(endpoint, "old-fixture", {});
        QTRY_VERIFY(server.hasPendingConnections());
        auto *old = server.nextPendingConnection();
        provider.start(endpoint, "new-fixture", {});
        QTRY_VERIFY(server.hasPendingConnections());
        auto *current = server.nextPendingConnection();
        QTRY_VERIFY(current->bytesAvailable() > 0);
        current->readAll();
        const QByteArray body = "{\"message\":{\"content\":\"new only\"},\"done\":true,\"done_reason\":\"stop\"}\n";
        current->write("HTTP/1.1 200 OK\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body);
        current->disconnectFromHost();
        old->disconnectFromHost();
        QTRY_COMPARE(complete.size(), 1);
        QCOMPARE(complete.first().first().toString(), "new only");
        QVERIFY(failed.isEmpty());
    }
    void cloudSuccessReportsTypedPhases()
    {
        FakeNetwork network;
        network.responses.push_back({200, QNetworkReply::NoError, completedStream("safe")});
        OpenAIProvider provider(nullptr, &network);
        QSignalSpy phase(&provider, &OpenAIProvider::phaseChanged);
        QSignalSpy complete(&provider, &OpenAIProvider::completed);
        provider.start(QUrl("https://fixture.invalid/v1/responses"), "fixture-model", "sk-test", {});
        QCOMPARE(phases(phase), QStringList({"validated", "request_started"}));
        network.replies.first()->deliver();
        QTRY_COMPARE(complete.size(), 1);
        QCOMPARE(phases(phase), QStringList({"validated", "request_started", "response_headers", "streaming", "completed"}));
        QCOMPARE(phase.at(2).at(1).toInt(), 200);
        QCOMPARE(phase.at(2).at(2).toInt(), 0);
        QCOMPARE(complete.first().first().toString(), "safe");
        qint64 elapsedMs = 0;
        for (const auto &arguments : phase) {
            QCOMPARE(arguments.size(), 4);
            QCOMPARE(arguments.at(0).metaType(), QMetaType::fromType<QString>());
            QCOMPARE(arguments.at(1).metaType(), QMetaType::fromType<int>());
            QCOMPARE(arguments.at(2).metaType(), QMetaType::fromType<int>());
            QCOMPARE(arguments.at(3).metaType(), QMetaType::fromType<qint64>());
            QVERIFY(arguments.at(3).toLongLong() >= elapsedMs);
            elapsedMs = arguments.at(3).toLongLong();
        }
    }
    void invalidConfigurationReportsFailedWithoutRequestPhase()
    {
        FakeNetwork network;
        OpenAIProvider provider(nullptr, &network);
        QSignalSpy phase(&provider, &OpenAIProvider::phaseChanged);
        QSignalSpy failed(&provider, &OpenAIProvider::failed);
        provider.start(QUrl("http://fixture.invalid/v1/responses"), "fixture-model", "sk-test", {});
        QCOMPARE(phases(phase), QStringList({"failed"}));
        QCOMPARE(failed.size(), 1);
        QCOMPARE(failed.first().first().toString(), "CONFIG_INVALID");
        QCOMPARE(phase.first().at(1).toInt(), 0);
        QCOMPARE(phase.first().at(2).toInt(), 0);
    }
    void cloudUnauthorizedReportsFailurePhase()
    {
        FakeNetwork network;
        network.responses.push_back({401, QNetworkReply::NoError, {}});
        OpenAIProvider provider(nullptr, &network);
        QSignalSpy phase(&provider, &OpenAIProvider::phaseChanged);
        QSignalSpy failed(&provider, &OpenAIProvider::failed);
        provider.start(QUrl("https://fixture.invalid/v1/responses"), "fixture-model", "sk-test", {});
        network.replies.first()->deliver();
        QTRY_COMPARE(failed.size(), 1);
        QCOMPARE(failed.first().first().toString(), "AUTH_FAILED");
        QCOMPARE(phases(phase), QStringList({"validated", "request_started", "response_headers", "failed"}));
        QCOMPARE(phase.last().at(1).toInt(), 401);
        QCOMPARE(phase.last().at(2).toInt(), 0);
    }
    void cloudNetworkFailureReportsFailurePhase()
    {
        FakeNetwork network;
        network.responses.push_back({0, QNetworkReply::HostNotFoundError, {}});
        OpenAIProvider provider(nullptr, &network);
        QSignalSpy phase(&provider, &OpenAIProvider::phaseChanged);
        QSignalSpy failed(&provider, &OpenAIProvider::failed);
        provider.start(QUrl("https://fixture.invalid/v1/responses"), "fixture-model", "sk-test", {});
        network.replies.first()->deliver();
        QTRY_COMPARE(failed.size(), 1);
        QCOMPARE(failed.first().first().toString(), "CLOUD_DNS_FAILED");
        QCOMPARE(phases(phase), QStringList({"validated", "request_started", "failed"}));
        QCOMPARE(phase.last().at(1).toInt(), 0);
        QCOMPARE(phase.last().at(2).toInt(), int(QNetworkReply::HostNotFoundError));
    }
    void networkFailureWithReadyDataIsNotHttpError()
    {
        FakeNetwork network;
        network.responses.push_back({0, QNetworkReply::HostNotFoundError, "data: {not-json}\n\n"});
        OpenAIProvider provider(nullptr, &network);
        QSignalSpy phase(&provider, &OpenAIProvider::phaseChanged);
        QSignalSpy failed(&provider, &OpenAIProvider::failed);
        provider.start(QUrl("https://fixture.invalid/v1/responses"), "fixture-model", "sk-test", {});
        network.replies.first()->deliver();
        QTRY_COMPARE(failed.size(), 1);
        QCOMPARE(failed.first().first().toString(), "CLOUD_DNS_FAILED");
        QCOMPARE(phases(phase), QStringList({"validated", "request_started", "failed"}));
        QCOMPARE(phase.last().at(2).toInt(), int(QNetworkReply::HostNotFoundError));
    }
    void cloudTransportErrors_data()
    {
        QTest::addColumn<int>("networkError");
        QTest::addColumn<QString>("code");
        QTest::addColumn<bool>("withBody");
        QTest::addColumn<int>("httpStatus");
        for (const auto &entry : QList<QPair<QNetworkReply::NetworkError, QString>>{
                 {QNetworkReply::HostNotFoundError, "CLOUD_DNS_FAILED"},
                 {QNetworkReply::ProxyNotFoundError, "CLOUD_PROXY_FAILED"},
                 {QNetworkReply::ProxyConnectionRefusedError, "CLOUD_PROXY_FAILED"},
                 {QNetworkReply::ProxyConnectionClosedError, "CLOUD_PROXY_FAILED"},
                 {QNetworkReply::ProxyTimeoutError, "CLOUD_PROXY_FAILED"},
                 {QNetworkReply::ProxyAuthenticationRequiredError, "CLOUD_PROXY_FAILED"},
                 {QNetworkReply::SslHandshakeFailedError, "CLOUD_TLS_FAILED"},
                 {QNetworkReply::ConnectionRefusedError, "CLOUD_CONNECTION_REFUSED"},
                 {QNetworkReply::TimeoutError, "CLOUD_NETWORK_TIMEOUT"},
                 {QNetworkReply::RemoteHostClosedError, "CLOUD_UNAVAILABLE"}}) {
            for (const bool withBody : {false, true})
                QTest::newRow(qPrintable(QString::number(entry.first) + (withBody ? "-body" : "-empty")))
                    << int(entry.first) << entry.second << withBody << 0;
        }
        for (const bool withBody : {false, true}) {
            QTest::newRow(withBody ? "proxy-407-body" : "proxy-407-empty")
                << int(QNetworkReply::ProxyAuthenticationRequiredError) << QString("CLOUD_PROXY_FAILED") << withBody << 407;
            QTest::newRow(withBody ? "http-407-body" : "http-407-empty")
                << int(QNetworkReply::NoError) << QString("CLOUD_PROXY_FAILED") << withBody << 407;
        }
    }
    void cloudTransportErrors()
    {
        QFETCH(int, networkError);
        QFETCH(QString, code);
        QFETCH(bool, withBody);
        QFETCH(int, httpStatus);
        FakeNetwork network;
        network.responses.push_back({httpStatus, QNetworkReply::NetworkError(networkError), withBody ? "private-invalid-body" : ""});
        OpenAIProvider provider(nullptr, &network);
        QSignalSpy failed(&provider, &OpenAIProvider::failed);
        QSignalSpy completed(&provider, &OpenAIProvider::completed);
        QSignalSpy phase(&provider, &OpenAIProvider::phaseChanged);
        provider.start(QUrl("https://fixture.invalid/v1/responses"), "fixture-model", "sk-test", {});
        network.replies.first()->deliver();
        QCOMPARE(failed.size(), 1);
        QCOMPARE(failed.first().first().toString(), code);
        QCOMPARE(completed.size(), 0);
        QCOMPARE(phase.last().at(1).toInt(), httpStatus);
        QCOMPARE(phase.last().at(2).toInt(), networkError);
        QCOMPARE(network.replies.size(), 1);
    }
    void malformedResponseReportsFailurePhase()
    {
        FakeNetwork network;
        network.responses.push_back({200, QNetworkReply::NoError, "data: {not-json}\n\n"});
        OpenAIProvider provider(nullptr, &network);
        QSignalSpy phase(&provider, &OpenAIProvider::phaseChanged);
        QSignalSpy failed(&provider, &OpenAIProvider::failed);
        provider.start(QUrl("https://fixture.invalid/v1/responses"), "fixture-model", "sk-test", {});
        network.replies.first()->deliver();
        QTRY_COMPARE(failed.size(), 1);
        QCOMPARE(failed.first().first().toString(), "PROTOCOL_INVALID");
        QCOMPARE(phases(phase), QStringList({"validated", "request_started", "response_headers", "streaming", "failed"}));
    }
    void cancelledAndExpiredRepliesCannotReportPhases()
    {
        FakeNetwork network;
        network.responses.push_back({200, QNetworkReply::NoError, completedStream("old")});
        network.responses.push_back({200, QNetworkReply::NoError, completedStream("new")});
        OpenAIProvider provider(nullptr, &network);
        QSignalSpy phase(&provider, &OpenAIProvider::phaseChanged);
        QSignalSpy complete(&provider, &OpenAIProvider::completed);
        provider.start(QUrl("https://fixture.invalid/v1/responses"), "old-model", "sk-test", {});
        auto *oldReply = network.replies.first();
        QVERIFY(QMetaObject::invokeMethod(oldReply, "readyRead", Qt::QueuedConnection));
        QVERIFY(QMetaObject::invokeMethod(oldReply, "finished", Qt::QueuedConnection));
        provider.start(QUrl("https://fixture.invalid/v1/responses"), "new-model", "sk-test", {});
        oldReply->deliver(true);
        QCoreApplication::processEvents();
        network.replies.last()->deliver();
        QTRY_COMPARE(complete.size(), 1);
        QCOMPARE(complete.first().first().toString(), "new");
        QCOMPARE(phases(phase), QStringList({"validated", "request_started", "validated", "request_started", "response_headers", "streaming", "completed"}));
    }
    void cloudCancellationSuppressesLateDiagnostics()
    {
        FakeNetwork network;
        network.responses.push_back({200, QNetworkReply::NoError, completedStream("old")});
        OpenAIProvider provider(nullptr, &network);
        QSignalSpy phase(&provider, &OpenAIProvider::phaseChanged);
        QSignalSpy complete(&provider, &OpenAIProvider::completed);
        QSignalSpy failed(&provider, &OpenAIProvider::failed);
        provider.start(QUrl("https://fixture.invalid/v1/responses"), "fixture-model", "sk-test", {});
        provider.cancel();
        provider.cancel();
        network.replies.first()->deliver(true);
        QCOMPARE(phases(phase), QStringList({"validated", "request_started"}));
        QVERIFY(complete.isEmpty());
        QVERIFY(failed.isEmpty());
    }
    void phaseListenerCanCancelBeforeNetworkStarts()
    {
        FakeNetwork network;
        OpenAIProvider provider(nullptr, &network);
        QSignalSpy phase(&provider, &OpenAIProvider::phaseChanged);
        connect(&provider, &OpenAIProvider::phaseChanged, &provider,
            [&](const QString &name, int, int, qint64) { if (name == "validated") provider.cancel(); });
        provider.start(QUrl("https://fixture.invalid/v1/responses"), "fixture-model", "sk-test", {});
        QCOMPARE(phases(phase), QStringList({"validated"}));
        QVERIFY(network.replies.isEmpty());
    }
    void cloudPhaseLogsContainOnlySafeMetadata()
    {
        QProcess process;
        process.start(QCoreApplication::applicationFilePath(), {"--cloud-phase-log-fixture"});
        QVERIFY(process.waitForFinished(5000));
        QCOMPARE(process.exitStatus(), QProcess::NormalExit);
        QCOMPARE(process.exitCode(), 0);
        const auto output = process.readAllStandardError();
        QVERIFY(!output.contains("synthetic-private"));
        QMap<qint64, QStringList> requestPhases;
        QMap<qint64, qint64> lastElapsed;
        for (const auto &line : output.split('\n')) {
            if (line.isEmpty()) continue;
            const auto document = QJsonDocument::fromJson(line);
            QVERIFY(document.isObject());
            const auto record = document.object();
            for (const auto &field : {"url", "endpoint", "address", "model", "key", "api_key", "body", "text", "input", "output"})
                QVERIFY(!record.contains(field));
            if (record.value("event") != "model.request.phase") continue;
            for (const auto &field : {"request_id", "elapsed_ms", "http_status", "network_error"})
                QVERIFY(record.value(field).isDouble());
            const auto requestId = record.value("request_id").toInteger();
            QVERIFY(requestId > 0);
            const auto elapsedMs = record.value("elapsed_ms").toInteger();
            QVERIFY(elapsedMs >= lastElapsed.value(requestId));
            lastElapsed.insert(requestId, elapsedMs);
            requestPhases[requestId].append(record.value("phase").toString());
            QCOMPARE(record.value("mode").toString(), "cloud");
        }
        const QList<QStringList> expected = {
            {"validated", "request_started", "response_headers", "streaming", "completed"},
            {"validated", "request_started", "response_headers", "failed"},
            {"validated", "request_started", "failed"},
            {"validated", "request_started", "response_headers", "streaming", "failed"},
            {"failed"}, {"validated", "request_started"}};
        QCOMPARE(requestPhases.values(), expected);
    }
};
int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    if (application.arguments().contains("--cloud-phase-log-fixture")) {
        cloudPhaseLogFixture();
        return 0;
    }
    ProviderTests tests;
    return QTest::qExec(&tests, argc, argv);
}
#include "provider_tests.moc"
