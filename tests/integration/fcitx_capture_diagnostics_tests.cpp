#include "selection-agent/fcitxwriter.h"
#include "diagnostics/logging.h"
#include <QDBusConnection>
#include <QDBusContext>
#include <QDBusMessage>
#include <QJsonDocument>
#include <QTemporaryFile>
#include <QTest>
#include <QTimer>
#include <cstdio>
#include <unistd.h>

using namespace Selection;
static const QString Service = "org.deepin.AISelection.FcitxBridge1";
static const QString Token(32, 'a');
class CaptureFixture final : public QObject, protected QDBusContext {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.deepin.AISelection.FcitxBridge1")
public:
    QString result = Token;
    int delay = 0;
    bool error = false;
    bool wrongType = false;
    int captures = 0;
    QStringList cancelled;
public slots:
    QString Capture(const QString &, const QString &)
    {
        ++captures;
        setDelayedReply(true);
        const auto reply = error ? message().createErrorReply("org.example.synthetic_PRIVATE", "private-error-body")
            : message().createReply(wrongType ? QVariantList{42} : QVariantList{result});
        const auto bus = connection();
        QTimer::singleShot(delay, this, [bus, reply] { bus.send(reply); });
        return {};
    }
    void Cancel(const QString &token) { cancelled.append(token); }
};
class CapturedLog final {
public:
    CapturedLog()
    {
        if (!file_.open()) qFatal("Cannot open synthetic log sink");
        std::fflush(stderr);
        saved_ = dup(STDERR_FILENO);
        if (saved_ < 0 || dup2(file_.handle(), STDERR_FILENO) < 0) qFatal("Cannot capture synthetic log");
    }
    ~CapturedLog()
    {
        std::fflush(stderr);
        dup2(saved_, STDERR_FILENO);
        close(saved_);
    }
    QByteArray bytes() { std::fflush(stderr); file_.seek(0); return file_.readAll(); }
    QList<QJsonObject> records()
    {
        QList<QJsonObject> records;
        for (const auto &line : bytes().split('\n'))
            if (!line.isEmpty()) records.append(QJsonDocument::fromJson(line).object());
        return records;
    }
private:
    QTemporaryFile file_;
    int saved_ = -1;
};
class CaptureDiagnosticsTests final : public QObject {
    Q_OBJECT
    QDBusConnection peer_ = QDBusConnection::connectToBus(QDBusConnection::SessionBus, "capture-fixture");
    CaptureFixture fixture_;
private slots:
    void initTestCase()
    {
        QVERIFY(peer_.isConnected());
        QVERIFY(peer_.registerObject("/org/deepin/AISelection/FcitxBridge1", &fixture_, QDBusConnection::ExportAllSlots));
    }
    void init()
    {
        fixture_.result = Token;
        fixture_.delay = 0;
        fixture_.error = false;
        fixture_.wrongType = false;
        fixture_.captures = 0;
        fixture_.cancelled.clear();
        QVERIFY(peer_.registerService(Service));
        Log::setLevel(Log::Level::Debug);
    }
    void cleanup() { peer_.unregisterService(Service); Log::setLevel(Log::Level::Off); }
    void resultDiagnostics_data()
    {
        QTest::addColumn<QString>("reply");
        QTest::addColumn<QString>("code");
        QTest::addColumn<bool>("available");
        QTest::newRow("ready") << Token << "CAPTURE_READY" << true;
        QTest::newRow("legacy") << "" << "CAPTURE_LEGACY_REJECTED" << false;
        for (const auto &reason : {"CALLER_INVALID", "INPUT_INVALID", "NO_CONTEXT", "PROTECTED", "TERMINAL",
                 "NOT_FOCUSED", "PROGRAM_MISMATCH", "SELECTION_MISMATCH", "CAPACITY", "RANDOM_FAILED"}) {
            const auto code = QString("CAPTURE_%1").arg(reason);
            QTest::newRow(reason) << code << code << false;
        }
        QTest::newRow("untrusted-upper") << "SYNTHETIC_PRIVATE_REPLY" << "CAPTURE_PROTOCOL_INVALID" << false;
        QTest::newRow("bad-token") << QString(32, 'G') << "CAPTURE_PROTOCOL_INVALID" << false;
        QTest::newRow("long-token") << QString(33, 'a') << "CAPTURE_PROTOCOL_INVALID" << false;
        QTest::newRow("trailing-newline") << Token + '\n' << "CAPTURE_PROTOCOL_INVALID" << false;
    }
    void resultDiagnostics()
    {
        QFETCH(QString, reply);
        QFETCH(QString, code);
        QFETCH(bool, available);
        fixture_.result = reply;
        CapturedLog log;
        FcitxWriter writer;
        bool done = false;
        bool actual = false;
        writer.capture("private-selection", "/private/program", [&](bool value) { actual = value; done = true; });
        QTRY_VERIFY(done);
        QCOMPARE(actual, available);
        const auto records = log.records();
        QCOMPARE(records.size(), 2);
        QCOMPARE(records[0].value("event").toString(), "writeback.capture.owner");
        QCOMPARE(records[0].value("code").toString(), "OWNER_READY");
        QCOMPARE(records[1].value("event").toString(), "writeback.capture.reply");
        QCOMPARE(records[1].value("code").toString(), code);
        QVERIFY(records[0].value("request_id").toInteger() > 0);
        QCOMPARE(records[0].value("request_id"), records[1].value("request_id"));
        for (const auto &record : records) QVERIFY(record.value("elapsed_ms").toInteger(-1) >= 0);
        const auto bytes = log.bytes();
        for (const auto &secret : {"private-selection", "/private/program", "SYNTHETIC_PRIVATE_REPLY"})
            QVERIFY(!bytes.contains(secret));
        QVERIFY(!bytes.contains(Token.toUtf8()));
        QCOMPARE(fixture_.captures, 1);
        writer.cancel();
        if (available) QTRY_COMPARE(fixture_.cancelled.size(), 1);
        else QCOMPARE(fixture_.cancelled.size(), 0);
    }
    void transportDiagnostics_data()
    {
        QTest::addColumn<QString>("kind");
        QTest::addColumn<QString>("code");
        QTest::newRow("missing-owner") << "missing" << "OWNER_MISSING";
        QTest::newRow("capture-error") << "error" << "DBUS_ERROR";
        QTest::newRow("capture-timeout") << "timeout" << "DBUS_TIMEOUT";
        QTest::newRow("wrong-signature") << "signature" << "DBUS_ERROR";
    }
    void transportDiagnostics()
    {
        QFETCH(QString, kind);
        QFETCH(QString, code);
        if (kind == "missing") QVERIFY(peer_.unregisterService(Service));
        fixture_.error = kind == "error";
        fixture_.wrongType = kind == "signature";
        fixture_.delay = kind == "timeout" ? 700 : 0;
        CapturedLog log;
        FcitxWriter writer;
        bool done = false;
        writer.capture("private-selection", "/private/program", [&](bool value) { QVERIFY(!value); done = true; });
        QTRY_VERIFY(done);
        if (kind == "timeout") QTest::qWait(250);
        const auto records = log.records();
        QCOMPARE(records.size(), kind == "missing" ? 1 : 2);
        QCOMPARE(records.back().value("code").toString(), code);
        QCOMPARE(fixture_.captures, kind == "missing" ? 0 : 1);
        QVERIFY(!log.bytes().contains("private"));
        QCOMPARE(fixture_.cancelled.size(), 0);
    }
    void loggingOffAndRuntimeSwitch()
    {
        CapturedLog log;
        FcitxWriter writer;
        Log::setLevel(Log::Level::Off);
        bool done = false;
        writer.capture("private-selection", "private-program", [&](bool) { done = true; });
        QTRY_VERIFY(done);
        QVERIFY(log.bytes().isEmpty());
        Log::setLevel(Log::Level::Debug);
        done = false;
        writer.capture("private-selection", "private-program", [&](bool) { done = true; });
        QTRY_VERIFY(done);
        QCOMPARE(log.records().size(), 2);
    }
    void cancellationBeforeOwnerReply()
    {
        CapturedLog log;
        FcitxWriter writer;
        bool done = false;
        writer.capture("private-selection", "private-program", [&](bool) { done = true; });
        writer.cancel();
        QTest::qWait(100);
        QVERIFY(!done);
        QCOMPARE(fixture_.captures, 0);
        QCOMPARE(log.records().size(), 1);
        QCOMPARE(log.records().front().value("code").toString(), "CAPTURE_CANCELLED");
    }
    void lateReplies_data()
    {
        QTest::addColumn<QString>("reply");
        QTest::newRow("late-token") << Token;
        QTest::newRow("late-reason") << "CAPTURE_PROTECTED";
    }
    void lateReplies()
    {
        QFETCH(QString, reply);
        fixture_.result = reply;
        fixture_.delay = 100;
        CapturedLog log;
        FcitxWriter writer;
        bool stale = false;
        writer.capture("private-selection", "private-program", [&](bool) { stale = true; });
        QTRY_COMPARE(fixture_.captures, 1);
        fixture_.result = QString(32, 'b');
        fixture_.delay = 0;
        bool current = false;
        writer.capture("private-selection", "private-program", [&](bool available) { current = available; });
        QTRY_VERIFY(current);
        QTest::qWait(150);
        QVERIFY(!stale);
        const auto records = log.records();
        QCOMPARE(records.size(), 4);
        QCOMPARE(records.back().value("code").toString(), "CAPTURE_CANCELLED");
        QCOMPARE(records[0].value("request_id"), records.back().value("request_id"));
        QVERIFY(records[0].value("request_id") != records[1].value("request_id"));
        QCOMPARE(fixture_.cancelled, reply == Token ? QStringList{Token} : QStringList{});
        writer.cancel();
        QTRY_VERIFY(fixture_.cancelled.contains(QString(32, 'b')));
    }
    void destroyedWriterDropsCallback()
    {
        fixture_.delay = 100;
        bool done = false;
        auto *writer = new FcitxWriter;
        writer->capture("private-selection", "private-program", [&](bool) { done = true; });
        QTRY_COMPARE(fixture_.captures, 1);
        delete writer;
        QTest::qWait(150);
        QVERIFY(!done);
        QCOMPARE(fixture_.captures, 1);
    }
    void nameHandoverKeepsOriginalOwnerPinned()
    {
        fixture_.delay = 100;
        CapturedLog log;
        FcitxWriter writer;
        bool available = false;
        writer.capture("private-selection", "private-program", [&](bool value) { available = value; });
        QTRY_COMPARE(fixture_.captures, 1);
        auto replacement = QDBusConnection::connectToBus(QDBusConnection::SessionBus, "replacement-fixture");
        CaptureFixture other;
        QVERIFY(replacement.registerObject("/org/deepin/AISelection/FcitxBridge1", &other, QDBusConnection::ExportAllSlots));
        QVERIFY(peer_.unregisterService(Service));
        QVERIFY(replacement.registerService(Service));
        QTRY_VERIFY(available);
        writer.cancel();
        QTRY_COMPARE(fixture_.cancelled, QStringList{Token});
        QCOMPARE(other.captures, 0);
        QCOMPARE(other.cancelled.size(), 0);
        QCOMPARE(fixture_.captures, 1);
        replacement.unregisterService(Service);
        replacement.unregisterObject("/org/deepin/AISelection/FcitxBridge1");
        QDBusConnection::disconnectFromBus("replacement-fixture");
    }
};
QTEST_GUILESS_MAIN(CaptureDiagnosticsTests)
#include "fcitx_capture_diagnostics_tests.moc"
