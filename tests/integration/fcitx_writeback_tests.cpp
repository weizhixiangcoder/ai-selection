#include "selection-agent/fcitxwriter.h"
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QProcess>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTest>

using namespace Selection;
static QString fixturePath;
static const QString Original = QStringLiteral("  原文🙂  ");
class BridgeLifecycleTests final : public QObject {
    Q_OBJECT
    QProcess original_;
    QProcess replacement_;
    QTemporaryDir temporary_;
    QString owner()
    {
        const QDBusReply<QString> reply = QDBusConnection::sessionBus().interface()->serviceOwner(
            "org.deepin.AISelection.FcitxBridge1");
        return reply.isValid() ? reply.value() : QString{};
    }
    void start(QProcess &process)
    {
        auto environment = QProcessEnvironment::systemEnvironment();
        environment.remove("DISPLAY");
        environment.remove("WAYLAND_DISPLAY");
        environment.insert("XDG_CONFIG_HOME", temporary_.path());
        environment.insert("XDG_DATA_HOME", temporary_.path());
        process.setProcessEnvironment(environment);
        process.start(fixturePath, {"--disable=all"});
        QVERIFY(process.waitForStarted());
        QVERIFY2(process.waitForReadyRead(), process.readAllStandardError().constData());
        QVERIFY(process.readAllStandardOutput().contains("READY"));
    }
    QString bridge(const QString &method, const QVariantList &arguments)
    {
        auto message = QDBusMessage::createMethodCall("org.deepin.AISelection.FcitxBridge1",
            "/org/deepin/AISelection/FcitxBridge1", "org.deepin.AISelection.FcitxBridge1", method);
        message.setArguments(arguments);
        const QDBusReply<QString> reply = QDBusConnection::sessionBus().call(message, QDBus::Block, 1000);
        if (!reply.isValid()) qFatal("Synthetic Bridge call failed");
        return reply.value();
    }
private slots:
    void overlappingRestartPreservesServiceWithoutTakingOver()
    {
        QVERIFY(temporary_.isValid());
        QVERIFY(owner().isEmpty());
        start(original_);
        QTRY_VERIFY(!owner().isEmpty());
        const auto originalOwner = owner();
        const auto oldToken = bridge("Capture", {Original, "synthetic-editor"});
        QVERIFY(!oldToken.isEmpty());
        start(replacement_);
        QCOMPARE(owner(), originalOwner);
        QCOMPARE(bridge("Check", {oldToken}), "READY");
        original_.terminate();
        QVERIFY(original_.waitForFinished());
        QTRY_VERIFY_WITH_TIMEOUT(!owner().isEmpty() && owner() != originalOwner, 3000);
        const QDBusReply<uint> ownerPid = QDBusConnection::sessionBus().interface()->servicePid(
            "org.deepin.AISelection.FcitxBridge1");
        QVERIFY(ownerPid.isValid());
        QCOMPARE(qint64(ownerPid.value()), replacement_.processId());
        QCOMPARE(bridge("Check", {oldToken}), "LEASE_INVALID");
        const auto newToken = bridge("Capture", {Original, "synthetic-editor"});
        QVERIFY(!newToken.isEmpty());
        QCOMPARE(bridge("Check", {newToken}), "READY");
        QCOMPARE(bridge("Commit", {newToken, "synthetic replacement"}), "COMMIT_SENT");
        QCOMPARE(bridge("Commit", {newToken, "must-not-repeat"}), "LEASE_INVALID");
    }
    void queuedInstanceExitDoesNotStealOrResurrectService()
    {
        QVERIFY(owner().isEmpty());
        start(original_);
        QTRY_VERIFY(!owner().isEmpty());
        const auto originalOwner = owner();
        start(replacement_);
        QCOMPARE(owner(), originalOwner);
        replacement_.terminate();
        QVERIFY(replacement_.waitForFinished());
        QCOMPARE(owner(), originalOwner);
        original_.terminate();
        QVERIFY(original_.waitForFinished());
        QTRY_VERIFY(owner().isEmpty());
        QTest::qWait(100);
        QVERIFY(owner().isEmpty());
    }
    void cleanup()
    {
        for (auto *process : {&replacement_, &original_}) {
            if (process->state() == QProcess::NotRunning) continue;
            process->terminate();
            QVERIFY(process->waitForFinished());
        }
        QTRY_VERIFY(owner().isEmpty());
    }
};
class FcitxTests final : public QObject {
    Q_OBJECT
    QProcess fixture_;
    QTemporaryDir temporary_;
    QVariant control(const QString &method, const QVariantList &arguments = {})
    {
        auto message = QDBusMessage::createMethodCall("org.deepin.AISelection.BridgeFixture", "/fixture",
            "org.deepin.AISelection.BridgeFixture", method);
        message.setArguments(arguments);
        const auto reply = QDBusConnection::sessionBus().call(message, QDBus::Block, 1000);
        if (reply.type() == QDBusMessage::ErrorMessage) qFatal("Synthetic control failed");
        return reply.arguments().isEmpty() ? QVariant{} : reply.arguments().front();
    }
    QString bridge(const QString &method, const QVariantList &arguments, const QDBusConnection &bus = QDBusConnection::sessionBus())
    {
        auto message = QDBusMessage::createMethodCall("org.deepin.AISelection.FcitxBridge1",
            "/org/deepin/AISelection/FcitxBridge1", "org.deepin.AISelection.FcitxBridge1", method);
        message.setArguments(arguments);
        const QDBusReply<QString> reply = bus.call(message, QDBus::Block, 1000);
        if (!reply.isValid()) qFatal("Synthetic Bridge call failed");
        return reply.value();
    }
private slots:
    void initTestCase()
    {
        QVERIFY(temporary_.isValid());
        auto environment = QProcessEnvironment::systemEnvironment();
        environment.remove("DISPLAY");
        environment.remove("WAYLAND_DISPLAY");
        environment.insert("XDG_CONFIG_HOME", temporary_.path());
        environment.insert("XDG_DATA_HOME", temporary_.path());
        fixture_.setProcessEnvironment(environment);
        fixture_.start(fixturePath, {"--disable=all"});
        QVERIFY(fixture_.waitForStarted());
        QVERIFY2(fixture_.waitForReadyRead(), fixture_.readAllStandardError().constData());
        QVERIFY(fixture_.readAllStandardOutput().contains("READY"));
    }
    void init() { control("Reset"); }
    void captureCommitAndOneShot()
    {
        FcitxWriter writer;
        bool captured = false;
        writer.capture(Original, "synthetic-editor", [&](bool available) { captured = available; });
        QTRY_VERIFY(captured);
        QString status;
        writer.check([&](const QString &value) { status = value; });
        QTRY_COMPARE(status, "READY");
        const auto output = QStringLiteral("  中文🙂\n    retained indentation  ");
        writer.commit(output, [&](const QString &value) { status = value; });
        QTRY_COMPARE(status, "COMMIT_SENT");
        QCOMPARE(control("Output").toString(), output);
        QCOMPARE(control("Count").toUInt(), 1u);
        writer.commit(output, [&](const QString &value) { status = value; });
        QCOMPARE(status, "LEASE_INVALID");
        QCOMPARE(control("Count").toUInt(), 1u);
    }
    void contextAndSelectionChanges()
    {
        const auto token = bridge("Capture", {Original, "synthetic-editor"});
        QVERIFY(!token.isEmpty());
        control("Focus", {false});
        QCOMPARE(bridge("Check", {token}), "TARGET_NOT_FOCUSED");
        QCOMPARE(bridge("Commit", {token, "output"}), "TARGET_NOT_FOCUSED");
        QCOMPARE(control("Count").toUInt(), 0u);
        control("Focus", {true});
        QCOMPARE(bridge("Commit", {token, "output"}), "LEASE_INVALID");
        const auto next = bridge("Capture", {Original, "synthetic-editor"});
        control("Change", {"changed", true});
        QCOMPARE(bridge("Commit", {next, "output"}), "SELECTION_CHANGED");
        QCOMPARE(control("Count").toUInt(), 0u);
    }
    void protectedAndWrongProgram()
    {
        QCOMPARE(bridge("Capture", {Original, "other-app"}), "CAPTURE_PROGRAM_MISMATCH");
        for (uint kind : {1u, 2u, 3u}) {
            control("Reset");
            const auto token = bridge("Capture", {Original, "synthetic-editor"});
            control("Protect", {kind});
            QCOMPARE(bridge("Commit", {token, "output"}), "TARGET_BLOCKED");
            QCOMPARE(bridge("Capture", {Original, "synthetic-editor"}),
                kind == 2 ? "CAPTURE_TERMINAL" : "CAPTURE_PROTECTED");
            QCOMPARE(control("Count").toUInt(), 0u);
        }
    }
    void captureRejectionReasons()
    {
        QCOMPARE(bridge("Capture", {"", "synthetic-editor"}), "CAPTURE_INPUT_INVALID");
        QCOMPARE(bridge("Capture", {QString(256 * 1024 + 1, 'a'), "synthetic-editor"}), "CAPTURE_INPUT_INVALID");
        QCOMPARE(bridge("Capture", {Original, ""}), "CAPTURE_PROGRAM_MISMATCH");
        control("Blur");
        QCOMPARE(bridge("Capture", {Original, "synthetic-editor"}), "CAPTURE_NO_CONTEXT");
        control("Reset");
        control("Change", {"other selection", true});
        QCOMPARE(bridge("Capture", {Original, "synthetic-editor"}), "CAPTURE_SELECTION_MISMATCH");
        QCOMPARE(control("Count").toUInt(), 0u);
    }
    void rejectionRemainsSafeForOlderClients()
    {
        const auto token = bridge("Capture", {Original, "/synthetic/path/synthetic-editor"});
        QVERIFY(!token.isEmpty());
        const auto reason = bridge("Capture", {Original, "other-app"});
        const QRegularExpression legacyPattern("^[0-9a-f]{32}$");
        QVERIFY(!legacyPattern.match(reason).hasMatch());
        auto message = QDBusMessage::createMethodCall("org.deepin.AISelection.FcitxBridge1",
            "/org/deepin/AISelection/FcitxBridge1", "org.deepin.AISelection.FcitxBridge1", "Cancel");
        message << reason;
        const auto reply = QDBusConnection::sessionBus().call(message, QDBus::Block, 1000);
        QVERIFY(reply.type() != QDBusMessage::ErrorMessage);
        QCOMPARE(bridge("Check", {token}), "READY");
        QCOMPARE(control("Count").toUInt(), 0u);
    }
    void invalidOutputAndCallerBinding()
    {
        const auto token = bridge("Capture", {Original, "synthetic-editor"});
        auto other = QDBusConnection::connectToBus(QDBusConnection::SessionBus, "other-writer");
        QCOMPARE(bridge("Commit", {token, "output"}, other), "LEASE_INVALID");
        QDBusConnection::disconnectFromBus("other-writer");
        QCOMPARE(bridge("Commit", {token, QString(128 * 1024 + 1, 'a')}), "OUTPUT_INVALID");
        QCOMPARE(bridge("Commit", {token, "output"}), "LEASE_INVALID");
        QCOMPARE(control("Count").toUInt(), 0u);
    }
    void unverifiedSurroundingAndCancellation()
    {
        control("Change", {"", false});
        auto token = bridge("Capture", {Original, "synthetic-editor"});
        QVERIFY(!token.isEmpty());
        QCOMPARE(bridge("Commit", {token, "output"}), "COMMIT_SENT");
        FcitxWriter writer;
        bool done = false;
        writer.capture(Original, "synthetic-editor", [&](bool available) { done = available; });
        QTRY_VERIFY(done);
        writer.cancel();
        QString status;
        writer.check([&](const QString &value) { status = value; });
        QCOMPARE(status, "LEASE_INVALID");
        QCOMPARE(control("Count").toUInt(), 1u);
    }
    void lostReplyIsUnknownAndNoRetry()
    {
        FcitxWriter writer;
        bool captured = false;
        writer.capture(Original, "synthetic-editor", [&](bool available) { captured = available; });
        QTRY_VERIFY(captured);
        control("DropReply");
        QString status;
        writer.commit("synthetic-commit", [&](const QString &value) { status = value; });
        QTRY_COMPARE(status, "OUTCOME_UNKNOWN");
        writer.commit("must-not-repeat", [&](const QString &value) { status = value; });
        QCOMPARE(status, "LEASE_INVALID");
        QVERIFY(fixture_.state() == QProcess::NotRunning || fixture_.waitForFinished());
        bool done = false;
        writer.capture(Original, "synthetic-editor", [&](bool available) { QVERIFY(!available); done = true; });
        QTRY_VERIFY(done);
    }
    void cleanupTestCase()
    {
        if (fixture_.state() == QProcess::NotRunning) return;
        control("Quit");
        QVERIFY(fixture_.waitForFinished());
    }
};
int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    fixturePath = application.arguments().value(1);
    FcitxTests tests;
    const auto result = QTest::qExec(&tests);
    BridgeLifecycleTests lifecycle;
    return QTest::qExec(&lifecycle) || result;
}
#include "fcitx_writeback_tests.moc"
