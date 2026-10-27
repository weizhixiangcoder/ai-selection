#include "ipc/channel.h"
#include "domain/contracts.h"
#include <QtTest>
#include <QProcess>
#include <QtEndian>
#include <sys/socket.h>
#include <unistd.h>
#include <fcntl.h>

using namespace Selection;
static QString agentExecutable;
class IpcTests : public QObject {
    Q_OBJECT
private slots:
    void closeWithPendingWriteDoesNotReenterDestroyedBuffer()
    {
        int failures = 0;
        for (int attempt = 0; attempt < 50; ++attempt) {
            int descriptors[2];
            QVERIFY(socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, descriptors) == 0);
            {
                Channel sender(descriptors[0]);
                connect(&sender, &Channel::failed, this, [&](const QString &) { ++failures; });
                QVERIFY(sender.send(envelope("Pending", "synthetic", {{"text", QString(4096, 'a')}})));
            }
            close(descriptors[1]);
        }
        QCOMPARE(failures, 0);
    }
    void fragmentedFrame()
    {
        int descriptors[2];
        QVERIFY(socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, descriptors) == 0);
        Channel receiver(descriptors[0]);
        QSignalSpy received(&receiver, &Channel::messageReceived);
        const auto message = envelope("Hello", "test");
        const auto json = QJsonDocument(message).toJson(QJsonDocument::Compact);
        QByteArray frame(4, '\0');
        qToBigEndian<quint32>(quint32(json.size()), frame.data());
        frame += json;
        for (const char byte : frame) { QCOMPARE(::write(descriptors[1], &byte, 1), 1); QCoreApplication::processEvents(); }
        QTRY_COMPARE(received.size(), 1);
        QCOMPARE(received.first().first().toJsonObject(), message);
        close(descriptors[1]);
    }
    void rejectOversizedHeader()
    {
        int descriptors[2];
        QVERIFY(socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, descriptors) == 0);
        Channel receiver(descriptors[0]);
        QSignalSpy failed(&receiver, &Channel::failed);
        QByteArray header(4, '\0');
        qToBigEndian<quint32>(quint32(MaximumFrameBytes + 1), header.data());
        QCOMPARE(::write(descriptors[1], header.data(), 4), 4);
        QTRY_COMPARE(failed.size(), 1);
        QCOMPARE(failed.first().first().toString(), "IPC_FRAME_LIMIT");
        close(descriptors[1]);
    }
    void privateChildHandshake()
    {
        int descriptors[2];
        QVERIFY(socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, descriptors) == 0);
        QProcess process;
        const int parent = descriptors[0];
        const int child = descriptors[1];
        process.setChildProcessModifier([parent, child] { close(parent); if (fcntl(child, F_SETFD, 0) != 0) _exit(127); });
        process.start(agentExecutable, {"--ipc-fd", QString::number(child), "--diagnostic-only"});
        QVERIFY(process.waitForStarted());
        close(child);
        Channel channel(parent);
        QSignalSpy messages(&channel, &Channel::messageReceived);
        QVERIFY(channel.send(envelope("Hello", {})));
        QTRY_VERIFY_WITH_TIMEOUT(messages.size() >= 1, 5000);
        const auto hello = messages.at(0).at(0).toJsonObject();
        QCOMPARE(hello.value("type").toString(), "Hello");
        const auto generation = hello.value("agent_generation").toString();
        QVERIFY(!generation.isEmpty());
        QVERIFY(channel.send(envelope("PolicyUpdate", generation, {{"enabled", true}, {"session_generation", "test-session"}})));
        QTRY_VERIFY(messages.size() >= 2);
        const auto ack = messages.at(1).at(0).toJsonObject();
        QCOMPARE(ack.value("type").toString(), "PolicyAck");
        QVERIFY(!ack.value("payload").toObject().value("enabled").toBool());
        QVERIFY(channel.send(envelope("PrepareWrite", generation)));
        QTRY_VERIFY(messages.size() >= 3);
        QCOMPARE(messages.at(2).at(0).toJsonObject().value("payload").toObject().value("status").toString(), "RejectedNoChange");
        QVERIFY(channel.send(envelope("Shutdown", generation)));
        QTRY_COMPARE(process.state(), QProcess::NotRunning);
        QCOMPARE(process.exitCode(), 0);
    }
    void rejectMalformedEnvelope()
    {
        for (const auto &field : {"type", "message_id", "agent_generation", "payload"}) {
            int descriptors[2];
            QVERIFY(socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, descriptors) == 0);
            Channel receiver(descriptors[0]);
            QSignalSpy failed(&receiver, &Channel::failed);
            auto message = envelope("Hello", "test");
            message.remove(field);
            const auto body = QJsonDocument(message).toJson(QJsonDocument::Compact);
            QByteArray frame(4, '\0');
            qToBigEndian<quint32>(quint32(body.size()), frame.data());
            frame += body;
            QCOMPARE(::write(descriptors[1], frame.constData(), frame.size()), frame.size());
            QTRY_COMPARE(failed.size(), 1);
            QCOMPARE(failed.first().first().toString(), "IPC_PROTOCOL_INVALID");
            close(descriptors[1]);
        }
    }
};
int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    if (argc < 2) return 64;
    agentExecutable = QString::fromLocal8Bit(argv[1]);
    int testArgc = 1;
    IpcTests tests;
    return QTest::qExec(&tests, testArgc, argv);
}
#include "ipc_tests.moc"
