#include "ipc/channel.h"
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusArgument>
#include <QJsonDocument>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>
#include <QScopeGuard>
#include <QtTest>
#include <fcntl.h>
#include <cstring>
#include <sys/socket.h>
#include <unistd.h>
#include <xcb/xcb.h>

using namespace Selection;
static QString agentExecutable;
class SyntheticSession : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "com.deepin.SessionManager")
    Q_PROPERTY(bool Locked READ locked)
public:
    bool locked() const { return locked_; }
    void change(bool value) { locked_ = value; emit LockedChanged(value); }
signals:
    void LockedChanged(bool locked);
private:
    bool locked_ = true;
};
class SyntheticMonitor : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.deepin.dde.XEventMonitor1")
public slots:
    QString RegisterFullScreen() { return "0123456789abcdef0123456789abcdef"; }
    void UnregisterArea(const QString &) { }
signals:
    void ButtonPress(int button, int horizontal, int vertical, const QString &area);
    void ButtonRelease(int button, int horizontal, int vertical, const QString &area);
    void KeyPress(const QString &key, int horizontal, int vertical, const QString &area);
};
class LegacyMonitor : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "com.deepin.api.XEventMonitor")
public:
    QString area;
    int registrations = 0;
public slots:
    QString RegisterFullScreen() { ++registrations; return area; }
    bool UnregisterArea(const QString &) { return true; }
};
class CountingWriteBridge : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.deepin.AISelection.FcitxBridge1")
public:
    int captures = 0;
    int commits = 0;
public slots:
    QString Capture(const QString &, const QString &) { ++captures; return QString(32, QChar('a')); }
    QString Commit(const QString &, const QString &) { ++commits; return "COMMIT_SENT"; }
    QString Cancel(const QString &) { return "CANCELLED"; }
};
class DesktopGuardTests : public QObject {
    Q_OBJECT
private slots:
    void monitorReplyValidation_data()
    {
        QTest::addColumn<QString>("area");
        QTest::addColumn<bool>("accepted");
        QTest::addColumn<bool>("withoutRecord");
        QTest::newRow("legacy-success") << QString("0123456789abcdef0123456789abcdef") << true << false;
        QTest::newRow("proxy-error-string") << QString("the areas has been registered") << false << false;
        QTest::newRow("empty-area") << QString() << false << false;
        QTest::newRow("xrecord-unavailable-dde-fallback") << QString("0123456789abcdef0123456789abcdef") << true << true;
    }
    void monitorReplyValidation()
    {
        QVERIFY(qEnvironmentVariable("AI_SELECTION_SYNTHETIC_SESSION") == "1");
        QFETCH(QString, area);
        QFETCH(bool, accepted);
        QFETCH(bool, withoutRecord);
        QProcess display;
        const auto cleanupDisplay = qScopeGuard([&display] {
            if (display.state() != QProcess::NotRunning) {
                display.terminate();
                if (!display.waitForFinished(3000)) { display.kill(); display.waitForFinished(3000); }
            }
        });
        auto environment = QProcessEnvironment::systemEnvironment();
        if (withoutRecord) {
            display.start("Xephyr", {"-displayfd", "1", "-screen", "640x480", "-nolisten", "tcp",
                                     "-no-host-grab", "-ac", "-extension", "RECORD"});
            QVERIFY(display.waitForStarted());
            QVERIFY(display.waitForReadyRead(5000));
            const auto number = display.readAllStandardOutput().trimmed();
            bool numeric = false;
            number.toInt(&numeric);
            QVERIFY(numeric);
            environment.insert("DISPLAY", ":" + QString::fromLatin1(number));
        }
        auto bus = QDBusConnection::sessionBus();
        SyntheticSession session;
        session.change(false);
        LegacyMonitor monitor;
        monitor.area = area;
        QVERIFY(bus.registerService("com.deepin.SessionManager"));
        QVERIFY(bus.registerObject("/com/deepin/SessionManager", &session, QDBusConnection::ExportAllProperties | QDBusConnection::ExportAllSignals));
        QVERIFY(bus.registerService("com.deepin.api.XEventMonitor"));
        QVERIFY(bus.registerObject("/com/deepin/api/XEventMonitor", &monitor, QDBusConnection::ExportAllSlots));
        int descriptors[2];
        QVERIFY(socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, descriptors) == 0);
        QProcess process;
        const int parent = descriptors[0];
        const int child = descriptors[1];
        process.setChildProcessModifier([parent, child] { close(parent); if (fcntl(child, F_SETFD, 0) != 0) _exit(127); });
        process.setProcessEnvironment(environment);
        process.start(agentExecutable, {"--ipc-fd", QString::number(child), "--selection-backend", withoutRecord ? "x11" : "dde"});
        QVERIFY(process.waitForStarted());
        close(child);
        Channel channel(parent);
        QSignalSpy messages(&channel, &Channel::messageReceived);
        auto payload = [&](const QString &type) {
            QJsonObject result;
            for (const auto &arguments : messages) {
                const auto message = arguments.first().toJsonObject();
                if (message.value("type") == type) result = message;
            }
            return result;
        };
        QVERIFY(channel.send(envelope("Hello", {})));
        QTRY_VERIFY(!payload("Hello").isEmpty());
        const auto generation = payload("Hello").value("agent_generation").toString();
        QTRY_VERIFY(payload("LockState").value("payload").toObject().value("known").toBool());
        QVERIFY(channel.send(envelope("PolicyUpdate", generation, {{"enabled", true}, {"session_generation", "reply-validation"}})));
        auto monitorReply = [&] {
            for (const auto &arguments : messages) {
                const auto message = arguments.first().toJsonObject();
                const auto value = message.value("payload").toObject();
                if (message.value("type") == "Capabilities" && value.contains("dde_mouse")) return value;
            }
            return QJsonObject();
        };
        QTRY_VERIFY(!monitorReply().isEmpty());
        QCOMPARE(monitorReply().value("dde_mouse").toBool(), accepted);
        if (withoutRecord) {
            bool unavailable = false;
            for (const auto &arguments : messages) {
                const auto message = arguments.first().toJsonObject();
                const auto value = message.value("payload").toObject();
                if (message.value("type") == "Capabilities" && value.contains("x11_gesture"))
                    unavailable = !value.value("x11_gesture").toBool();
            }
            QVERIFY(unavailable);
        }
        if (!accepted) QCOMPARE(monitorReply().value("error").toString(), "DDE_MONITOR_INVALID_AREA");
        QVERIFY(channel.send(envelope("Shutdown", generation)));
        QTRY_COMPARE(process.state(), QProcess::NotRunning);
        QCOMPARE(process.exitCode(), 0);
        bus.unregisterObject("/com/deepin/SessionManager");
        bus.unregisterService("com.deepin.SessionManager");
        bus.unregisterObject("/com/deepin/api/XEventMonitor");
        bus.unregisterService("com.deepin.api.XEventMonitor");
    }
    void lockDisablesAndUnlockDoesNotEnable()
    {
        QVERIFY(qEnvironmentVariable("AI_SELECTION_SYNTHETIC_SESSION") == "1");
        auto bus = QDBusConnection::sessionBus();
        SyntheticSession session;
        SyntheticMonitor monitor;
        LegacyMonitor legacy;
        legacy.area = "the areas has been registered";
        QVERIFY(bus.registerService("com.deepin.SessionManager"));
        QVERIFY(bus.registerObject("/com/deepin/SessionManager", &session, QDBusConnection::ExportAllProperties | QDBusConnection::ExportAllSignals));
        QVERIFY(bus.registerService("org.deepin.dde.XEventMonitor1"));
        QVERIFY(bus.registerObject("/org/deepin/dde/XEventMonitor1", &monitor, QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals));
        QVERIFY(bus.registerService("com.deepin.api.XEventMonitor"));
        QVERIFY(bus.registerObject("/com/deepin/api/XEventMonitor", &legacy, QDBusConnection::ExportAllSlots));
        int descriptors[2];
        QVERIFY(socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, descriptors) == 0);
        QProcess process;
        const int parent = descriptors[0];
        const int child = descriptors[1];
        process.setChildProcessModifier([parent, child] { close(parent); if (fcntl(child, F_SETFD, 0) != 0) _exit(127); });
        process.start(agentExecutable, {"--ipc-fd", QString::number(child), "--log-level", "debug", "--selection-backend", "dde"});
        QVERIFY(process.waitForStarted());
        close(child);
        Channel channel(parent);
        QSignalSpy messages(&channel, &Channel::messageReceived);
        auto find = [&](const QString &type) {
            QJsonObject result;
            for (const auto &arguments : messages) {
                const auto message = arguments.first().toJsonObject();
                if (message.value("type").toString() == type) result = message;
            }
            return result;
        };
        QVERIFY(channel.send(envelope("Hello", {})));
        QTRY_VERIFY_WITH_TIMEOUT(!find("Hello").isEmpty(), 5000);
        const auto generation = find("Hello").value("agent_generation").toString();
        QTRY_VERIFY_WITH_TIMEOUT(find("LockState").value("payload").toObject().value("known").toBool(), 5000);
        QVERIFY(find("LockState").value("payload").toObject().value("locked").toBool());
        QVERIFY(channel.send(envelope("PolicyUpdate", generation, {{"enabled", true}, {"session_generation", "locked"}})));
        QTRY_COMPARE(find("PolicyAck").value("payload").toObject().value("session_generation").toString(), "locked");
        QVERIFY(!find("PolicyAck").value("payload").toObject().value("enabled").toBool());
        session.change(false);
        QTRY_VERIFY(!find("LockState").value("payload").toObject().value("locked").toBool(true));
        QVERIFY(!find("PolicyAck").value("payload").toObject().value("enabled").toBool());
        QVERIFY(channel.send(envelope("PolicyUpdate", generation, {{"enabled", true}, {"session_generation", "unlocked"}})));
        QTRY_COMPARE(find("PolicyAck").value("payload").toObject().value("session_generation").toString(), "unlocked");
        QVERIFY(find("PolicyAck").value("payload").toObject().value("enabled").toBool());
        QTRY_VERIFY_WITH_TIMEOUT(find("Capabilities").value("payload").toObject().value("dde_mouse").toBool(), 5000);
        QProcess fixture;
        fixture.start(QFileInfo(agentExecutable).dir().filePath("selection-fixture"), {"--guard-layout"});
        QVERIFY(fixture.waitForStarted());
        QTRY_VERIFY_WITH_TIMEOUT(bus.interface()->isServiceRegistered("internal.SelectionFixture").value(), 5000);
        QTest::qWait(900);
        auto *connection = xcb_connect(nullptr, nullptr);
        QVERIFY(!xcb_connection_has_error(connection));
        const auto root = xcb_setup_roots_iterator(xcb_get_setup(connection)).data->root;
        auto atom = [connection](const char *name) {
            auto *reply = xcb_intern_atom_reply(connection, xcb_intern_atom(connection, false, strlen(name), name), nullptr);
            const auto result = reply ? reply->atom : quint32(XCB_ATOM_NONE);
            free(reply);
            return result;
        };
        const auto sourceReply = bus.call(QDBusMessage::createMethodCall("internal.SelectionFixture", "/fixture", "internal.SelectionFixture", "SourceWindow"));
        QVERIFY(sourceReply.type() == QDBusMessage::ReplyMessage);
        const xcb_window_t source = sourceReply.arguments().first().toULongLong();
        QVERIFY(source);
        const auto activeAtom = atom("_NET_ACTIVE_WINDOW");
        xcb_change_property(connection, XCB_PROP_MODE_REPLACE, root, activeAtom, XCB_ATOM_WINDOW, 32, 1, &source);
        xcb_flush(connection);
        QTest::qWait(100);
        auto select = [&] {
            monitor.ButtonPress(1, 500, 500, "0123456789abcdef0123456789abcdef");
            QTest::qWait(50);
            auto message = QDBusMessage::createMethodCall("internal.SelectionFixture", "/fixture", "internal.SelectionFixture", "Select");
            bus.asyncCall(message);
            QTest::qWait(250);
            monitor.ButtonRelease(1, 500, 500, "0123456789abcdef0123456789abcdef");
        };
        messages.clear();
        select();
        QTRY_VERIFY_WITH_TIMEOUT(!find("SelectionReady").isEmpty(), 5000);
        const auto selected = find("SelectionReady").value("payload").toObject();
        QCOMPARE(selected.value("text").toString(), QStringLiteral("  SAFE 中文🙂 tail  "));
        QCOMPARE(selected.value("write_capability").toString(), "unsupported");
        QVERIFY(channel.send(envelope("FcitxCommit", generation, {{"session_generation", "unlocked"},
            {"selection_id", "stale-selection"}, {"transaction_id", "synthetic-stale-write"}, {"text", "must-not-write"}})));
        QTRY_VERIFY(!find("FcitxOutcome").isEmpty());
        QCOMPARE(find("FcitxOutcome").value("payload").toObject().value("code").toString(), "WRITE_REJECTED");
        QCOMPARE(selected.value("candidate_id").toString(), find("Candidate").value("payload").toObject().value("candidate_id").toString());
        messages.clear();
        monitor.KeyPress("a", 500, 500, "0123456789abcdef0123456789abcdef");
        monitor.KeyPress("Escape", 500, 500, "wrong-area");
        QTest::qWait(50);
        QVERIFY(find("OverlayDismissed").isEmpty());
        monitor.KeyPress("Escape", 500, 500, "0123456789abcdef0123456789abcdef");
        QTRY_VERIFY(!find("OverlayDismissed").isEmpty());
        messages.clear();
        select();
        QTRY_VERIFY(!find("SelectionReady").isEmpty());
        monitor.ButtonPress(4, 500, 500, "0123456789abcdef0123456789abcdef");
        QTRY_VERIFY(!find("OutsideClick").isEmpty());
        messages.clear();
        select();
        QTRY_VERIFY(!find("SelectionReady").isEmpty());
        xcb_window_t other = root;
        xcb_change_property(connection, XCB_PROP_MODE_REPLACE, root, activeAtom, XCB_ATOM_WINDOW, 32, 1, &other);
        xcb_flush(connection);
        QTRY_VERIFY(!find("TargetInvalidated").isEmpty());
        xcb_change_property(connection, XCB_PROP_MODE_REPLACE, root, activeAtom, XCB_ATOM_WINDOW, 32, 1, &source);
        xcb_flush(connection);
        QTest::qWait(50);
        messages.clear();
        monitor.ButtonPress(1, 500, 500, "0123456789abcdef0123456789abcdef");
        QTRY_VERIFY(!find("Candidate").isEmpty());
        QVERIFY(channel.send(envelope("CancelRead", generation, {{"session_generation", "unlocked"},
            {"candidate_id", find("Candidate").value("payload").toObject().value("candidate_id")}})));
        QTest::qWait(100);
        auto message = QDBusMessage::createMethodCall("internal.SelectionFixture", "/fixture", "internal.SelectionFixture", "Select");
        bus.asyncCall(message);
        QTest::qWait(250);
        monitor.ButtonRelease(1, 500, 500, "0123456789abcdef0123456789abcdef");
        QTest::qWait(250);
        QVERIFY(find("SelectionReady").isEmpty());
        messages.clear();
        select();
        QTRY_VERIFY_WITH_TIMEOUT(!find("SelectionReady").isEmpty(), 5000);
        auto clearCall = QDBusMessage::createMethodCall("internal.SelectionFixture", "/fixture", "internal.SelectionFixture", "ClearSelections");
        auto delayedCall = QDBusMessage::createMethodCall("internal.SelectionFixture", "/fixture", "internal.SelectionFixture", "SelectAfter");
        delayedCall << 400;
        QVERIFY(bus.call(clearCall).type() == QDBusMessage::ReplyMessage);
        QTest::qWait(150);
        messages.clear();
        monitor.ButtonPress(1, 500, 500, "0123456789abcdef0123456789abcdef");
        QTest::qWait(50);
        monitor.ButtonRelease(1, 500, 500, "0123456789abcdef0123456789abcdef");
        QVERIFY(bus.call(delayedCall).type() == QDBusMessage::ReplyMessage);
        QTest::qWait(200);
        QVERIFY(find("SelectionReady").isEmpty());
        QVERIFY(find("SelectionRejected").isEmpty());
        QTRY_VERIFY_WITH_TIMEOUT(!find("SelectionReady").isEmpty(), 3000);
        QCOMPARE(find("SelectionReady").value("payload").toObject().value("text").toString(), QStringLiteral("  SAFE 中文🙂 tail  "));
        QVERIFY(find("SelectionRejected").isEmpty());
        QVERIFY(bus.call(clearCall).type() == QDBusMessage::ReplyMessage);
        QTest::qWait(150);
        messages.clear();
        monitor.ButtonPress(1, 500, 500, "0123456789abcdef0123456789abcdef");
        QTest::qWait(50);
        monitor.ButtonRelease(1, 500, 500, "0123456789abcdef0123456789abcdef");
        QVERIFY(bus.call(delayedCall).type() == QDBusMessage::ReplyMessage);
        QTRY_VERIFY(!find("Candidate").isEmpty());
        QTest::qWait(150);
        QVERIFY(channel.send(envelope("CancelRead", generation, {{"session_generation", "unlocked"},
            {"candidate_id", find("Candidate").value("payload").toObject().value("candidate_id")}})));
        QTest::qWait(700);
        QVERIFY(find("SelectionReady").isEmpty());
        QVERIFY(bus.call(clearCall).type() == QDBusMessage::ReplyMessage);
        QTest::qWait(150);
        messages.clear();
        monitor.ButtonPress(1, 500, 500, "0123456789abcdef0123456789abcdef");
        QTest::qWait(50);
        monitor.ButtonRelease(1, 500, 500, "0123456789abcdef0123456789abcdef");
        auto expiredCall = QDBusMessage::createMethodCall("internal.SelectionFixture", "/fixture", "internal.SelectionFixture", "SelectAfter");
        expiredCall << 1800;
        QVERIFY(bus.call(expiredCall).type() == QDBusMessage::ReplyMessage);
        QTRY_VERIFY_WITH_TIMEOUT(!find("SelectionRejected").isEmpty(), 3000);
        QVERIFY(find("SelectionReady").isEmpty());
        QCOMPARE(find("SelectionRejected").value("payload").toObject().value("error").toString(), "CAPTURE_TIMEOUT");
        QTest::qWait(800);
        QVERIFY(find("SelectionReady").isEmpty());
        messages.clear();
        auto pointCall = QDBusMessage::createMethodCall("internal.SelectionFixture", "/fixture", "internal.SelectionFixture", "PrimaryPoint");
        const auto pointReply = bus.call(pointCall);
        QVERIFY(pointReply.type() == QDBusMessage::ReplyMessage);
        const auto point = qdbus_cast<QVariantMap>(pointReply.arguments().first());
        int horizontal = point.value("x").toInt();
        int vertical = point.value("y").toInt();
        QVERIFY(horizontal > 0 && vertical > 0);
        monitor.ButtonPress(1, horizontal, vertical, "0123456789abcdef0123456789abcdef");
        QTest::qWait(40);
        auto primaryCall = QDBusMessage::createMethodCall("internal.SelectionFixture", "/fixture", "internal.SelectionFixture", "SelectPrimaryControl");
        QVERIFY(bus.call(primaryCall).type() == QDBusMessage::ReplyMessage);
        QTest::qWait(40);
        monitor.ButtonRelease(1, horizontal, vertical, "0123456789abcdef0123456789abcdef");
        QTRY_VERIFY_WITH_TIMEOUT(!find("SelectionReady").isEmpty() || !find("SelectionRejected").isEmpty(), 5000);
        const auto primaryResult = find("SelectionReady").value("payload").toObject();
        QVERIFY2(!primaryResult.isEmpty(), qPrintable(QJsonDocument(find("SelectionRejected")).toJson()));
        QCOMPARE(primaryResult.value("text").toString(), QStringLiteral("SAFE_PRIMARY 中文 terminal/browser synthetic text"));
        QCOMPARE(primaryResult.value("capture_method").toString(), QStringLiteral("primary"));
        QCOMPARE(primaryResult.value("write_capability").toString(), "unsupported");
        QCOMPARE(primaryResult.value("privacy_verified").toBool(), true);
        auto compatibilityGesture = [&] {
            messages.clear();
            monitor.ButtonPress(1, 900, 650, "0123456789abcdef0123456789abcdef");
            QTest::qWait(40);
            QVERIFY(bus.call(primaryCall).type() == QDBusMessage::ReplyMessage);
            QTest::qWait(40);
            monitor.ButtonRelease(1, 900, 650, "0123456789abcdef0123456789abcdef");
        };
        compatibilityGesture();
        QTRY_VERIFY_WITH_TIMEOUT(!find("SelectionReady").isEmpty() || !find("SelectionRejected").isEmpty(), 5000);
        const auto compatible = find("SelectionReady").value("payload").toObject();
        QVERIFY2(!compatible.isEmpty(), qPrintable(QJsonDocument(find("SelectionRejected")).toJson()));
        QCOMPARE(compatible.value("capture_method").toString(), "primary-compat");
        QCOMPARE(compatible.value("privacy_verified").toBool(true), false);
        QCOMPARE(compatible.value("write_capability").toString(), "unsupported");
        messages.clear();
        process.readAllStandardError();
        monitor.ButtonPress(1, 900, 650, "0123456789abcdef0123456789abcdef");
        QTest::qWait(40);
        monitor.ButtonRelease(1, 900, 650, "0123456789abcdef0123456789abcdef");
        QTest::qWait(90);
        QVERIFY(bus.call(primaryCall).type() == QDBusMessage::ReplyMessage);
        QTRY_VERIFY_WITH_TIMEOUT(!find("SelectionReady").isEmpty(), 5000);
        const auto eventWakeLog = process.readAllStandardError();
        QVERIFY2(eventWakeLog.contains("capture.primary.wakeup"), "fresh PRIMARY after release must wake the active capture");
        const auto wakeCandidate = find("Candidate").value("payload").toObject();
        const auto wakeSelection = find("SelectionReady").value("payload").toObject();
        QVERIFY(!wakeCandidate.value("candidate_id").toString().isEmpty());
        QVERIFY(!wakeSelection.value("selection_id").toString().isEmpty());
        QCOMPARE(wakeSelection.value("candidate_id"), wakeCandidate.value("candidate_id"));
        QCOMPARE(wakeSelection.value("session_generation"), wakeCandidate.value("session_generation"));
        QCOMPARE(wakeSelection.value("session_generation").toString(), QStringLiteral("unlocked"));
        QCOMPARE(wakeSelection.value("text").toString(), QStringLiteral("SAFE_PRIMARY 中文 terminal/browser synthetic text"));
        QCOMPARE(wakeSelection.value("capture_method").toString(), QStringLiteral("primary-compat"));
        QCOMPARE(wakeSelection.value("privacy_verified").toBool(true), false);
        QCOMPARE(wakeSelection.value("write_capability").toString(), QStringLiteral("unsupported"));
        QTest::qWait(150);
        int readyCount = 0;
        for (const auto &arguments : messages)
            if (arguments.first().toJsonObject().value("type") == "SelectionReady") ++readyCount;
        QCOMPARE(readyCount, 1);
        QVERIFY(channel.send(envelope("PolicyUpdate", generation, {{"enabled", true}, {"primary_compatibility", false}, {"session_generation", "strict"}})));
        QTRY_COMPARE(find("PolicyAck").value("payload").toObject().value("session_generation").toString(), "strict");
        compatibilityGesture();
        QTRY_VERIFY_WITH_TIMEOUT(!find("SelectionRejected").isEmpty(), 5000);
        QVERIFY(find("SelectionReady").isEmpty());
        auto delayedPrimaryRejected = [&](int pointX, int pointY, const QString &session, const QString &error) {
            messages.clear();
            process.readAllStandardError();
            monitor.ButtonPress(1, pointX, pointY, "0123456789abcdef0123456789abcdef");
            QTest::qWait(40);
            monitor.ButtonRelease(1, pointX, pointY, "0123456789abcdef0123456789abcdef");
            QTest::qWait(90);
            QVERIFY(find("SelectionReady").isEmpty());
            QVERIFY(bus.call(primaryCall).type() == QDBusMessage::ReplyMessage);
            QTRY_VERIFY_WITH_TIMEOUT(!find("SelectionRejected").isEmpty(), 5000);
            const auto rejection = find("SelectionRejected").value("payload").toObject();
            const auto candidate = find("Candidate").value("payload").toObject();
            QVERIFY(!candidate.value("candidate_id").toString().isEmpty());
            QCOMPARE(rejection.value("candidate_id"), candidate.value("candidate_id"));
            QCOMPARE(rejection.value("session_generation").toString(), session);
            QVERIFY(!rejection.value("error").toString().isEmpty());
            if (!error.isEmpty()) QCOMPARE(rejection.value("error").toString(), error);
            const auto lateLog = process.readAllStandardError();
            QVERIFY(lateLog.contains("capture.primary.wakeup"));
            QVERIFY(!lateLog.contains("capture.primary.convert.request"));
            QTest::qWait(150);
            QVERIFY(find("SelectionReady").isEmpty());
        };
        delayedPrimaryRejected(900, 650, "strict", {});
        QVERIFY(channel.send(envelope("PolicyUpdate", generation, {{"enabled", true}, {"primary_compatibility", true}, {"session_generation", "compat"}})));
        QTRY_COMPARE(find("PolicyAck").value("payload").toObject().value("session_generation").toString(), "compat");
        auto passwordCall = QDBusMessage::createMethodCall("internal.SelectionFixture", "/fixture", "internal.SelectionFixture", "ControlPoint");
        passwordCall << "safe-password";
        const auto passwordReply = bus.call(passwordCall);
        QVERIFY(passwordReply.type() == QDBusMessage::ReplyMessage);
        const auto passwordPoint = qdbus_cast<QVariantMap>(passwordReply.arguments().first());
        messages.clear();
        monitor.ButtonPress(1, passwordPoint.value("x").toInt(), passwordPoint.value("y").toInt(), "0123456789abcdef0123456789abcdef");
        QTest::qWait(40);
        QVERIFY(bus.call(primaryCall).type() == QDBusMessage::ReplyMessage);
        QTest::qWait(40);
        monitor.ButtonRelease(1, passwordPoint.value("x").toInt(), passwordPoint.value("y").toInt(), "0123456789abcdef0123456789abcdef");
        QTRY_VERIFY_WITH_TIMEOUT(!find("SelectionRejected").isEmpty(), 5000);
        QCOMPARE(find("SelectionRejected").value("payload").toObject().value("error").toString(), "POLICY_BLOCKED");
        QVERIFY(find("SelectionReady").isEmpty());
        delayedPrimaryRejected(passwordPoint.value("x").toInt(), passwordPoint.value("y").toInt(), "compat", "POLICY_BLOCKED");
        messages.clear();
        monitor.ButtonPress(1, horizontal, vertical, "0123456789abcdef0123456789abcdef");
        QTest::qWait(40);
        QVERIFY(bus.call(primaryCall).type() == QDBusMessage::ReplyMessage);
        QTest::qWait(40);
        monitor.ButtonRelease(1, horizontal, vertical, "0123456789abcdef0123456789abcdef");
        QTRY_VERIFY_WITH_TIMEOUT(!find("SelectionReady").isEmpty(), 5000);
        messages.clear();
        QProcess shell;
        shell.start(QFileInfo(agentExecutable).dir().filePath("selection-fixture"), {"--embedded-shell"});
        QVERIFY(shell.waitForStarted());
        QVERIFY(shell.waitForReadyRead(5000));
        const auto wrapper = shell.readLine().trimmed().toUInt();
        QVERIFY(wrapper);
        if (!shell.canReadLine()) QVERIFY(shell.waitForReadyRead(5000));
        QVERIFY(shell.readLine().trimmed().toUInt());
        if (!shell.canReadLine()) QVERIFY(shell.waitForReadyRead(5000));
        const auto container = shell.readLine().trimmed().toUInt();
        QVERIFY(container);
        xcb_map_window(connection, container);
        xcb_reparent_window(connection, source, container, 0, 0);
        xcb_map_window(connection, source);
        xcb_change_property(connection, XCB_PROP_MODE_REPLACE, root, activeAtom, XCB_ATOM_WINDOW, 32, 1, &wrapper);
        xcb_flush(connection);
        QTest::qWait(150);
        const auto embeddedPointReply = bus.call(pointCall);
        QVERIFY(embeddedPointReply.type() == QDBusMessage::ReplyMessage);
        const auto embeddedPoint = qdbus_cast<QVariantMap>(embeddedPointReply.arguments().first());
        horizontal = embeddedPoint.value("x").toInt();
        vertical = embeddedPoint.value("y").toInt();
        process.readAllStandardError();
        CountingWriteBridge writeBridge;
        QVERIFY(bus.registerService("org.deepin.AISelection.FcitxBridge1"));
        QVERIFY(bus.registerObject("/org/deepin/AISelection/FcitxBridge1", &writeBridge, QDBusConnection::ExportAllSlots));
        messages.clear();
        monitor.ButtonPress(1, horizontal, vertical, "0123456789abcdef0123456789abcdef");
        QTest::qWait(40);
        QVERIFY(bus.call(primaryCall).type() == QDBusMessage::ReplyMessage);
        QTest::qWait(40);
        monitor.ButtonRelease(1, horizontal, vertical, "0123456789abcdef0123456789abcdef");
        QTRY_VERIFY2_WITH_TIMEOUT(!find("SelectionReady").isEmpty() || !find("SelectionRejected").isEmpty(),
            process.readAllStandardError().constData(), 5000);
        const auto embedded = find("SelectionReady").value("payload").toObject();
        QVERIFY2(!embedded.isEmpty(), qPrintable(QJsonDocument(find("SelectionRejected")).toJson()));
        QCOMPARE(embedded.value("pid").toInt(), int(fixture.processId()));
        QCOMPARE(embedded.value("source_window").toDouble(), double(wrapper));
        QCOMPARE(embedded.value("capture_window").toDouble(), double(source));
        QCOMPARE(embedded.value("text").toString(), QStringLiteral("SAFE_PRIMARY 中文 terminal/browser synthetic text"));
        QTest::qWait(150);
        QVERIFY(find("FcitxCapability").isEmpty());
        QCOMPARE(writeBridge.captures, 0);
        QVERIFY(channel.send(envelope("FcitxCommit", generation, {{"session_generation", "compat"},
            {"selection_id", embedded.value("selection_id")}, {"transaction_id", "embedded-write-denied"}, {"text", "must-not-write"}})));
        QTRY_COMPARE(find("FcitxOutcome").value("payload").toObject().value("code").toString(), "WRITE_REJECTED");
        QCOMPARE(writeBridge.commits, 0);
        messages.clear();
        xcb_unmap_window(connection, source);
        xcb_map_window(connection, source);
        xcb_flush(connection);
        QTRY_VERIFY(!find("TargetInvalidated").isEmpty());
        QTest::qWait(150);
        QVERIFY(find("SelectionReady").isEmpty());
        messages.clear();
        monitor.ButtonPress(1, horizontal, vertical, "0123456789abcdef0123456789abcdef");
        QTest::qWait(40);
        monitor.ButtonRelease(1, horizontal, vertical, "0123456789abcdef0123456789abcdef");
        QTest::qWait(20);
        xcb_unmap_window(connection, container);
        xcb_map_window(connection, container);
        xcb_flush(connection);
        QVERIFY(bus.call(delayedCall).type() == QDBusMessage::ReplyMessage);
        QTRY_VERIFY(!find("TargetInvalidated").isEmpty());
        QTest::qWait(600);
        QVERIFY(find("SelectionReady").isEmpty());
        messages.clear();
        monitor.ButtonPress(1, horizontal, vertical, "0123456789abcdef0123456789abcdef");
        QTest::qWait(40);
        QVERIFY(bus.call(primaryCall).type() == QDBusMessage::ReplyMessage);
        QTest::qWait(40);
        monitor.ButtonRelease(1, horizontal, vertical, "0123456789abcdef0123456789abcdef");
        QTRY_VERIFY_WITH_TIMEOUT(!find("SelectionReady").isEmpty(), 5000);
        messages.clear();
        xcb_reparent_window(connection, container, root, 0, 0);
        xcb_reparent_window(connection, container, wrapper, 0, 0);
        xcb_map_window(connection, container);
        xcb_flush(connection);
        QTRY_VERIFY(!find("TargetInvalidated").isEmpty());
        QVERIFY(find("SelectionReady").isEmpty());
        messages.clear();
        monitor.ButtonPress(1, horizontal, vertical, "0123456789abcdef0123456789abcdef");
        QTest::qWait(40);
        QVERIFY(bus.call(primaryCall).type() == QDBusMessage::ReplyMessage);
        monitor.ButtonRelease(1, horizontal, vertical, "0123456789abcdef0123456789abcdef");
        QTRY_VERIFY_WITH_TIMEOUT(!find("SelectionReady").isEmpty(), 5000);
        auto popupCall = QDBusMessage::createMethodCall("internal.SelectionFixture", "/fixture", "internal.SelectionFixture", "UnboundPopup");
        const auto popupReply = bus.call(popupCall);
        QVERIFY(popupReply.type() == QDBusMessage::ReplyMessage);
        const auto popup = popupReply.arguments().first().toUInt();
        QVERIFY(popup);
        messages.clear();
        xcb_change_property(connection, XCB_PROP_MODE_REPLACE, root, activeAtom, XCB_ATOM_WINDOW, 32, 1, &popup);
        xcb_flush(connection);
        QTRY_VERIFY(!find("TargetInvalidated").isEmpty());
        xcb_change_property(connection, XCB_PROP_MODE_REPLACE, root, activeAtom, XCB_ATOM_WINDOW, 32, 1, &wrapper);
        xcb_flush(connection);
        QTest::qWait(150);
        QVERIFY(find("SelectionReady").isEmpty());
        QCOMPARE(writeBridge.captures, 0);
        QCOMPARE(writeBridge.commits, 0);
        bus.unregisterObject("/org/deepin/AISelection/FcitxBridge1");
        bus.unregisterService("org.deepin.AISelection.FcitxBridge1");
        xcb_reparent_window(connection, source, root, 0, 0);
        xcb_flush(connection);
        shell.terminate();
        QVERIFY(shell.waitForFinished());
        fixture.terminate();
        QVERIFY(fixture.waitForFinished(2000));
        QTRY_VERIFY(!find("TargetInvalidated").isEmpty());
        xcb_disconnect(connection);
        messages.clear();
        session.change(true);
        QTRY_VERIFY2(!find("SessionLocked").isEmpty(), qPrintable(QString("state=%1 exit=%2 stderr=%3")
            .arg(int(process.state())).arg(process.exitCode()).arg(QString::fromUtf8(process.readAllStandardError()))));
        QTRY_VERIFY(find("LockState").value("payload").toObject().value("locked").toBool());
        QVERIFY(channel.send(envelope("PolicyUpdate", generation, {{"enabled", true}, {"session_generation", "relocked"}})));
        QTRY_COMPARE(find("PolicyAck").value("payload").toObject().value("session_generation").toString(), "relocked");
        QVERIFY(!find("PolicyAck").value("payload").toObject().value("enabled").toBool());
        QVERIFY(bus.unregisterService("com.deepin.SessionManager"));
        QTRY_VERIFY(!find("LockState").value("payload").toObject().value("known").toBool(true));
        QVERIFY(channel.send(envelope("Shutdown", generation)));
        QTRY_COMPARE(process.state(), QProcess::NotRunning);
        QCOMPARE(process.exitCode(), 0);
        QCOMPARE(legacy.registrations, 0);
        bus.unregisterObject("/com/deepin/SessionManager");
        bus.unregisterObject("/org/deepin/dde/XEventMonitor1");
        bus.unregisterService("org.deepin.dde.XEventMonitor1");
        bus.unregisterObject("/com/deepin/api/XEventMonitor");
        bus.unregisterService("com.deepin.api.XEventMonitor");
    }
};
int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    if (argc != 2) return 64;
    agentExecutable = QString::fromLocal8Bit(argv[1]);
    DesktopGuardTests tests;
    int testArgc = 1;
    return QTest::qExec(&tests, testArgc, argv);
}
#include "desktop_guard_tests.moc"
