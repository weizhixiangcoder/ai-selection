#include "ai/ollamaprovider.h"
#include <QtTest>
#include <QTcpServer>
#include <QTcpSocket>

using namespace Selection;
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
};
QTEST_GUILESS_MAIN(ProviderTests)
#include "provider_tests.moc"
