#include "selection-agent/agent.h"
#include "diagnostics/logging.h"
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusContext>
#include <QDBusMessage>
#include <QEvent>
#include <QFile>
#include <QJsonDocument>
#include <QProcess>
#include <QtTest>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <csignal>
#include <limits>
#include <sys/socket.h>
#include <unistd.h>
#include <xcb/xfixes.h>

namespace Selection {
class FocusCheckBridge : public QObject, protected QDBusContext {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.deepin.AISelection.FcitxBridge1")
public:
    QString status = "TARGET_NOT_FOCUSED";
    QString outcome = "COMMIT_SENT";
    bool hold = false;
    bool holdCommit = false;
    int checks = 0;
    int captures = 0;
    int currentCommits = 0;
    int commits = 0;
    QDBusMessage pending;
    QList<QDBusMessage> pendingChecks;
    QDBusMessage pendingCommit;
public slots:
    QString Capture(const QString &, const QString &) { ++captures; return QStringLiteral("0123456789abcdef0123456789abcdef"); }
    QString Check(const QString &)
    {
        ++checks;
        if (hold) { setDelayedReply(true); pending = message(); pendingChecks.append(pending); return {}; }
        return status;
    }
    QString Commit(const QString &, const QString &)
    {
        ++commits;
        if (holdCommit) { setDelayedReply(true); pendingCommit = message(); return {}; }
        return outcome;
    }
    QString CommitCurrent(const QString &, const QString &, const QString &text)
    {
        ++currentCommits;
        return Commit({}, text);
    }
    QString Cancel(const QString &) { return "CANCELLED"; }
};
class AgentWakeTests : public QObject {
    Q_OBJECT
private:
    QProcess fixture_;
    xcb_window_t source_ = 0;
    xcb_timestamp_t revisionTime_ = 100;
    std::unique_ptr<Agent> agent_;
    std::unique_ptr<Channel> peer_;
    std::unique_ptr<QSignalSpy> messages_;
    static xcb_atom_t atom(xcb_connection_t *connection, const char *name)
    {
        auto *reply = xcb_intern_atom_reply(connection, xcb_intern_atom(connection, false, std::strlen(name), name), nullptr);
        const auto result = reply ? reply->atom : xcb_atom_t(XCB_ATOM_NONE);
        std::free(reply);
        return result;
    }
    QDBusMessage call(const QString &method)
    {
        return QDBusConnection::sessionBus().call(QDBusMessage::createMethodCall(
            "internal.SelectionFixture", "/fixture", "internal.SelectionFixture", method));
    }
    bool freshRevision()
    {
        const auto *extension = xcb_get_extension_data(agent_->x11_, &xcb_xfixes_id);
        auto *owner = xcb_get_selection_owner_reply(agent_->x11_, xcb_get_selection_owner(agent_->x11_, XCB_ATOM_PRIMARY), nullptr);
        if (!extension || !extension->present || !owner || !owner->owner) { std::free(owner); return false; }
        xcb_xfixes_selection_notify_event_t event{};
        event.response_type = extension->first_event + XCB_XFIXES_SELECTION_NOTIFY;
        event.subtype = XCB_XFIXES_SELECTION_EVENT_SET_SELECTION_OWNER;
        event.selection = XCB_ATOM_PRIMARY;
        event.owner = owner->owner;
        event.selection_timestamp = ++revisionTime_;
        std::free(owner);
        return agent_->primarySelection_->handle(reinterpret_cast<const xcb_generic_event_t *>(&event));
    }
    void dispatchWake()
    {
        QCoreApplication::sendPostedEvents(agent_.get(), QEvent::MetaCall);
    }
    void clearActiveWindow()
    {
        const quint32 events = XCB_EVENT_MASK_PROPERTY_CHANGE;
        xcb_change_window_attributes(agent_->x11_, agent_->root_, XCB_CW_EVENT_MASK, &events);
        const xcb_window_t none = XCB_WINDOW_NONE;
        xcb_change_property(agent_->x11_, XCB_PROP_MODE_REPLACE, agent_->root_, agent_->activeAtom_, XCB_ATOM_WINDOW, 32, 1, &none);
        std::free(xcb_get_input_focus_reply(agent_->x11_, xcb_get_input_focus(agent_->x11_), nullptr));
        agent_->drainXEvents();
    }
    void prepareWriteTarget()
    {
        agent_->fcitxEnabled_ = true;
        agent_->lockKnown_ = true;
        agent_->locked_ = false;
        agent_->writeSource_ = agent_->pressed_;
        agent_->writeHost_ = agent_->selectionSource_->host();
        agent_->writeSelection_ = "poll-selection";
        agent_->writeDeadline_ = Accessibility::monotonicMs() + 1500;
    }
    void completeRead(const QString &candidate, const QJsonObject &result)
    {
        agent_->accessibility_.blockSignals(false);
        emit agent_->accessibility_.captured(candidate, result);
        agent_->accessibility_.blockSignals(true);
    }
    int count(const QString &type) const
    {
        int total = 0;
        for (const auto &arguments : *messages_)
            if (arguments.first().toJsonObject().value("type").toString() == type) ++total;
        return total;
    }
    QJsonObject payload(const QString &type) const
    {
        for (const auto &arguments : *messages_) {
            const auto message = arguments.first().toJsonObject();
            if (message.value("type").toString() == type) return message.value("payload").toObject();
        }
        return {};
    }
private slots:
    void initTestCase()
    {
        QCOMPARE(qEnvironmentVariable("AI_SELECTION_SYNTHETIC_SESSION"), QStringLiteral("1"));
        fixture_.start(QCoreApplication::applicationDirPath() + "/selection-fixture", {"--guard-layout"});
        QVERIFY(fixture_.waitForStarted());
        QTRY_VERIFY_WITH_TIMEOUT(QDBusConnection::sessionBus().interface()->isServiceRegistered("internal.SelectionFixture").value(), 5000);
        const auto sourceReply = call("SourceWindow");
        QCOMPARE(sourceReply.type(), QDBusMessage::ReplyMessage);
        source_ = sourceReply.arguments().first().toULongLong();
        QVERIFY(source_);
    }
    void init()
    {
        int descriptors[2];
        QVERIFY(socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, descriptors) == 0);
        agent_ = std::make_unique<Agent>(descriptors[0], true);
        peer_ = std::make_unique<Channel>(descriptors[1]);
        messages_ = std::make_unique<QSignalSpy>(peer_.get(), &Channel::messageReceived);
        agent_->x11_ = xcb_connect(nullptr, nullptr);
        QVERIFY(!xcb_connection_has_error(agent_->x11_));
        agent_->root_ = xcb_setup_roots_iterator(xcb_get_setup(agent_->x11_)).data->root;
        agent_->activeAtom_ = atom(agent_->x11_, "_NET_ACTIVE_WINDOW");
        agent_->pidAtom_ = atom(agent_->x11_, "_NET_WM_PID");
        xcb_map_window(agent_->x11_, source_);
        xcb_change_property(agent_->x11_, XCB_PROP_MODE_REPLACE, agent_->root_, agent_->activeAtom_, XCB_ATOM_WINDOW, 32, 1, &source_);
        agent_->selectionSource_ = std::make_unique<X11SelectionSource>(agent_->x11_, agent_->root_);
        QVERIFY(agent_->selectionSource_->bind(source_, 900, 650));
        agent_->pressed_ = agent_->selectionSource_->document();
        QCOMPARE(agent_->pressed_.pid, fixture_.processId());
        agent_->horizontal_ = 900;
        agent_->vertical_ = 650;
        agent_->primarySelection_ = std::make_unique<PrimarySelection>(agent_->x11_, agent_->root_);
        QVERIFY(agent_->primarySelection_->available());
        QCOMPARE(call("SelectPrimaryControl").type(), QDBusMessage::ReplyMessage);
        agent_->drainXEvents();
        agent_->primarySelection_->arm();
        connect(agent_->primarySelection_.get(), &PrimarySelection::ownerChanged, agent_.get(), &Agent::wakePrimary, Qt::QueuedConnection);
        agent_->enabled_ = true;
        agent_->released_ = true;
        agent_->fcitxEnabled_ = false;
        agent_->session_ = "wake-session";
        agent_->candidate_ = "wake-candidate";
        agent_->pressedAt_ = 0;
        agent_->captureDeadline_ = Accessibility::monotonicMs() + 1200;
        agent_->accessibility_.blockSignals(true);
        QVERIFY(agent_->readSourceCurrent());
    }
    void cleanup()
    {
        if (fixture_.state() == QProcess::Running) ::kill(fixture_.processId(), SIGCONT);
        agent_.reset();
        messages_.reset();
        peer_.reset();
    }
    void writerActiveChangeRetainsLeaseButCannotAuthorizeCommit()
    {
        agent_->wpsWriterPrimary_ = true;
        agent_->fcitxEnabled_ = true;
        agent_->lockKnown_ = true;
        agent_->locked_ = false;
        agent_->writeSource_ = agent_->pressed_;
        agent_->writeHost_ = agent_->selectionSource_->host();
        agent_->writeSelection_ = "original-selection";
        QVERIFY(agent_->writeSourceAlive());
        clearActiveWindow();
        QCOMPARE(agent_->writeSelection_, QStringLiteral("original-selection"));
        QVERIFY(agent_->writeSourceAlive());
        agent_->commitFcitx({{"transaction_id", "unfocused-write"}, {"session_generation", agent_->session_},
            {"selection_id", "original-selection"}, {"text", "synthetic-result"}});
        QTRY_COMPARE(count("FcitxOutcome"), 1);
        QCOMPARE(payload("FcitxOutcome").value("code").toString(), QStringLiteral("TARGET_CHANGED"));
        QVERIFY(agent_->writeSelection_.isEmpty());
        QVERIFY(!agent_->fcitxDispatched_);
    }
    void writerOutsideClickStillCancelsRetainedLease()
    {
        agent_->wpsWriterPrimary_ = true;
        agent_->writeSelection_ = "original-selection";
        clearActiveWindow();
        QCOMPARE(agent_->writeSelection_, QStringLiteral("original-selection"));
        agent_->beginSelection(1, 900, 650, {}, false);
        QVERIFY(agent_->writeSelection_.isEmpty());
    }
    void writebackFocusDiagnostics_data()
    {
        QTest::addColumn<QString>("scenario");
        QTest::addColumn<QString>("stage");
        QTest::addColumn<QString>("outcome");
        QTest::newRow("host-timeout") << QString("host") << QString("HOST_ACTIVE_WAIT") << QString("FOCUS_TIMEOUT");
        QTest::newRow("ic-timeout") << QString("ic") << QString("ORIGINAL_IC_WAIT") << QString("FOCUS_TIMEOUT");
        QTest::newRow("ic-recovers") << QString("recovers") << QString("COMMIT_DISPATCHED") << QString("COMMIT_SENT");
        QTest::newRow("unknown-no-retry") << QString("unknown") << QString("COMMIT_DISPATCHED") << QString("OUTCOME_UNKNOWN");
        QTest::newRow("late-check") << QString("late") << QString("CHECK_DEADLINE") << QString("TARGET_CHANGED");
        QTest::newRow("cancelled-check") << QString("cancel") << QString("BRIDGE_CHECK_WAIT") << QString("WRITE_CANCELLED");
        QTest::newRow("superseded-check") << QString("supersede") << QString("COMMIT_DISPATCHED") << QString("COMMIT_SENT");
    }
    void writebackFocusDiagnostics()
    {
        QFETCH(QString, scenario);
        QFETCH(QString, stage);
        QFETCH(QString, outcome);
        FocusCheckBridge bridge;
        auto bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, "focus-diagnostic-bridge");
        QVERIFY(bus.registerService("org.deepin.AISelection.FcitxBridge1"));
        const auto unregister = qScopeGuard([&] {
            bus.unregisterObject("/org/deepin/AISelection/FcitxBridge1");
            bus.unregisterService("org.deepin.AISelection.FcitxBridge1");
            QDBusConnection::disconnectFromBus("focus-diagnostic-bridge");
        });
        QVERIFY(bus.registerObject("/org/deepin/AISelection/FcitxBridge1", &bridge, QDBusConnection::ExportAllSlots));
        bool captured = false;
        agent_->fcitxWriter_.capture("synthetic-private-selection", "synthetic-host", [&](bool success) { captured = success; });
        QTRY_VERIFY(captured);
        agent_->fcitxEnabled_ = true;
        agent_->lockKnown_ = true;
        agent_->locked_ = false;
        agent_->writeSource_ = agent_->pressed_;
        agent_->writeHost_ = agent_->selectionSource_->host();
        agent_->writeSelection_ = "synthetic-private-selection";
        QVERIFY(agent_->writeSourceAlive());
        const auto ownWindow = xcb_generate_id(agent_->x11_);
        xcb_create_window(agent_->x11_, XCB_COPY_FROM_PARENT, ownWindow, agent_->root_, 0, 0, 10, 10, 0,
            XCB_WINDOW_CLASS_INPUT_OUTPUT, XCB_COPY_FROM_PARENT, 0, nullptr);
        const auto destroyWindow = qScopeGuard([&] { xcb_destroy_window(agent_->x11_, ownWindow); xcb_flush(agent_->x11_); });
        agent_->internalWindows_.insert(ownWindow);
        if (scenario == "host")
            xcb_change_property(agent_->x11_, XCB_PROP_MODE_REPLACE, agent_->root_, agent_->activeAtom_, XCB_ATOM_WINDOW, 32, 1, &ownWindow);
        bridge.hold = scenario == "late" || scenario == "cancel" || scenario == "supersede";
        if (scenario == "unknown") bridge.outcome = "OUTCOME_UNKNOWN";
        auto *temporary = std::tmpfile();
        QVERIFY(temporary);
        const int saved = dup(STDERR_FILENO);
        QVERIFY(saved >= 0);
        const auto previousLevel = Log::level();
        const auto restore = qScopeGuard([&] { dup2(saved, STDERR_FILENO); close(saved); std::fclose(temporary); Log::setLevel(previousLevel); });
        QVERIFY(dup2(fileno(temporary), STDERR_FILENO) >= 0);
        Log::setLevel(Log::Level::Debug);
        agent_->commitFcitx({{"transaction_id", "synthetic-private-transaction"}, {"session_generation", agent_->session_},
            {"selection_id", agent_->writeSelection_}, {"text", "synthetic-private-result"}});
        if (scenario != "host") QTRY_VERIFY(bridge.checks > 0);
        if (scenario == "recovers" || scenario == "unknown") bridge.status = "READY";
        if (scenario == "late" || scenario == "cancel") {
            QTRY_VERIFY(bridge.pending.type() == QDBusMessage::MethodCallMessage);
            if (scenario == "late") agent_->writeDeadline_ = Accessibility::monotonicMs() - 1;
            else agent_->cancelFcitx();
            QVERIFY(bus.send(bridge.pending.createReply(QVariant("READY"))));
        }
        if (scenario == "supersede") {
            QTRY_VERIFY(bridge.pending.type() == QDBusMessage::MethodCallMessage);
            const auto oldReply = bridge.pending.createReply(QVariant("READY"));
            agent_->cancelFcitx();
            QTRY_COMPARE(count("FcitxOutcome"), 1);
            QCOMPARE(payload("FcitxOutcome").value("code").toString(), QStringLiteral("WRITE_CANCELLED"));
            captured = false;
            agent_->fcitxWriter_.capture("synthetic-private-new-selection", "synthetic-host", [&](bool success) { captured = success; });
            QTRY_VERIFY(captured);
            agent_->writeSource_ = agent_->pressed_;
            agent_->writeHost_ = agent_->selectionSource_->host();
            agent_->writeSelection_ = "synthetic-private-new-selection";
            agent_->commitFcitx({{"transaction_id", "synthetic-private-new-transaction"}, {"session_generation", agent_->session_},
                {"selection_id", agent_->writeSelection_}, {"text", "synthetic-private-new-result"}});
            QTRY_COMPARE(bridge.checks, 2);
            QVERIFY(bus.send(oldReply));
            QTest::qWait(50);
            QCOMPARE(count("FcitxOutcome"), 1);
            QCOMPARE(bridge.commits, 0);
            QCOMPARE(agent_->writeTransaction_, QStringLiteral("synthetic-private-new-transaction"));
            QVERIFY(bus.send(bridge.pending.createReply(QVariant("READY"))));
        }
        const int expectedOutcomes = scenario == "supersede" ? 2 : 1;
        QTRY_COMPARE_WITH_TIMEOUT(count("FcitxOutcome"), expectedOutcomes, 2500);
        QCOMPARE(messages_->last().first().toJsonObject().value("payload").toObject().value("code").toString(), outcome);
        const bool submitted = scenario == "recovers" || scenario == "unknown" || scenario == "supersede";
        QCOMPARE(bridge.commits, submitted ? 1 : 0);
        const int checksBeforeIdle = bridge.checks;
        QTest::qWait(100);
        agent_->pollFcitx();
        QCOMPARE(count("FcitxOutcome"), expectedOutcomes);
        QCOMPARE(bridge.commits, submitted ? 1 : 0);
        QCOMPARE(bridge.checks, checksBeforeIdle);
        QVERIFY(agent_->writeTransaction_.isEmpty());
        QVERIFY(agent_->writeFocusStage_.isEmpty());
        QCOMPARE(agent_->writeStartedAt_, qint64(0));
        std::fflush(temporary);
        std::rewind(temporary);
        QFile diagnostics;
        QVERIFY(diagnostics.open(fileno(temporary), QIODevice::ReadOnly));
        const auto bytes = diagnostics.readAll();
        QVERIFY(!bytes.contains("synthetic-private"));
        int terminalRecords = 0;
        QStringList waitingStages;
        qint64 lastElapsed = 0;
        for (const auto &line : bytes.split(char(10))) {
            const auto record = QJsonDocument::fromJson(line).object();
            const auto event = record.value("event").toString();
            if (event != "writeback.focus.wait" && event != "writeback.focus.final") continue;
            QVERIFY(record.value("elapsed_ms").isDouble());
            const auto elapsed = record.value("elapsed_ms").toInteger();
            QVERIFY(elapsed >= lastElapsed);
            lastElapsed = elapsed;
            QVERIFY(!record.contains("window") && !record.contains("token") && !record.contains("text"));
            if (event == "writeback.focus.wait") waitingStages.append(record.value("code").toString());
            else {
                ++terminalRecords;
                const auto expected = scenario == "supersede" && terminalRecords == 1 ? QString("BRIDGE_CHECK_WAIT") : stage;
                QCOMPARE(record.value("code").toString(), expected);
                if (scenario == "host" || scenario == "ic") QVERIFY(elapsed >= 1000);
                lastElapsed = 0;
            }
        }
        QCOMPARE(terminalRecords, expectedOutcomes);
        QStringList expectedStages;
        if (scenario == "host") expectedStages = {"HOST_ACTIVE_WAIT"};
        else if (scenario == "ic") expectedStages = {"BRIDGE_CHECK_WAIT", "ORIGINAL_IC_WAIT"};
        else if (scenario == "cancel") expectedStages = {"BRIDGE_CHECK_WAIT"};
        else if (scenario == "late") expectedStages = {"BRIDGE_CHECK_WAIT", "CHECK_DEADLINE"};
        else if (scenario == "supersede") expectedStages = {"BRIDGE_CHECK_WAIT", "BRIDGE_CHECK_WAIT", "COMMIT_DISPATCHED"};
        else expectedStages = {"BRIDGE_CHECK_WAIT", "ORIGINAL_IC_WAIT", "COMMIT_DISPATCHED"};
        QCOMPARE(waitingStages, expectedStages);
        if (scenario == "host") QCOMPARE(bridge.checks, 0);
    }
    void oldWritebackPollCannotEnterNewTransaction()
    {
        const auto ownWindow = xcb_generate_id(agent_->x11_);
        xcb_create_window(agent_->x11_, XCB_COPY_FROM_PARENT, ownWindow, agent_->root_, 0, 0, 10, 10, 0,
            XCB_WINDOW_CLASS_INPUT_OUTPUT, XCB_COPY_FROM_PARENT, 0, nullptr);
        const auto destroyWindow = qScopeGuard([&] { xcb_destroy_window(agent_->x11_, ownWindow); xcb_flush(agent_->x11_); });
        agent_->internalWindows_.insert(ownWindow);
        xcb_change_property(agent_->x11_, XCB_PROP_MODE_REPLACE, agent_->root_, agent_->activeAtom_, XCB_ATOM_WINDOW, 32, 1, &ownWindow);
        prepareWriteTarget();
        agent_->writeTransaction_ = "old-poll-transaction";
        agent_->pollFcitx();
        QCOMPARE(agent_->writeFocusStage_, QStringLiteral("HOST_ACTIVE_WAIT"));
        agent_->cancelFcitx();
        xcb_change_property(agent_->x11_, XCB_PROP_MODE_REPLACE, agent_->root_, agent_->activeAtom_, XCB_ATOM_WINDOW, 32, 1, &source_);
        prepareWriteTarget();
        agent_->writeTransaction_ = "new-poll-transaction";
        QTest::qWait(120);
        QCOMPARE(agent_->writeTransaction_, QStringLiteral("new-poll-transaction"));
        QVERIFY(!agent_->fcitxDispatched_);
        QCOMPARE(count("FcitxOutcome"), 1);
    }
    void duplicatePollCannotFinishDispatchedWrite_data()
    {
        QTest::addColumn<bool>("current");
        QTest::newRow("lease") << false;
        QTest::newRow("current") << true;
    }
    void duplicatePollCannotFinishDispatchedWrite()
    {
        QFETCH(bool, current);
        FocusCheckBridge bridge;
        bridge.holdCommit = true;
        auto bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, "dispatched-poll-bridge");
        QVERIFY(bus.registerService("org.deepin.AISelection.FcitxBridge1"));
        const auto unregister = qScopeGuard([&] {
            bus.unregisterObject("/org/deepin/AISelection/FcitxBridge1");
            bus.unregisterService("org.deepin.AISelection.FcitxBridge1");
            QDBusConnection::disconnectFromBus("dispatched-poll-bridge");
        });
        QVERIFY(bus.registerObject("/org/deepin/AISelection/FcitxBridge1", &bridge, QDBusConnection::ExportAllSlots));
        bool prepared = false;
        QTest::qWait(30);
        if (current) agent_->fcitxWriter_.prepareCurrent([&](bool available) { prepared = available; });
        else agent_->fcitxWriter_.capture("poll-selection", "synthetic-host", [&](bool available) { prepared = available; });
        QTRY_VERIFY(prepared);
        QCOMPARE(bridge.captures, current ? 0 : 1);
        prepareWriteTarget();
        agent_->writeCompatibility_ = current;
        const QString transaction = "in-flight-transaction";
        agent_->writeTransaction_ = transaction;
        agent_->fcitxDispatched_ = true;
        const auto finished = [this, transaction](const QString &outcome) {
            if (agent_->writeTransaction_ == transaction) agent_->finishFcitx(outcome);
        };
        if (current) agent_->fcitxWriter_.commitCurrent("poll-selection", "synthetic-host", "synthetic-result", finished);
        else agent_->fcitxWriter_.commit("synthetic-result", finished);
        QTRY_COMPARE(bridge.commits, 1);
        agent_->pollFcitx();
        agent_->writeDeadline_ = Accessibility::monotonicMs() - 1;
        agent_->pollFcitx();
        QTest::qWait(30);
        QCOMPARE(agent_->writeTransaction_, QStringLiteral("in-flight-transaction"));
        QVERIFY(agent_->fcitxDispatched_);
        QCOMPARE(count("FcitxOutcome"), 0);
        QCOMPARE(bridge.commits, 1);
        QCOMPARE(bridge.currentCommits, current ? 1 : 0);
        QVERIFY(bus.send(bridge.pendingCommit.createReply(QVariant("COMMIT_SENT"))));
        QTRY_COMPARE(count("FcitxOutcome"), 1);
        QCOMPARE(payload("FcitxOutcome").value("code").toString(), QStringLiteral("COMMIT_SENT"));
    }
    void lateCheckCannotFinishDispatchedWrite_data()
    {
        QTest::addColumn<QString>("status");
        QTest::newRow("ready") << QString("READY");
        QTest::newRow("not-focused") << QString("TARGET_NOT_FOCUSED");
        QTest::newRow("blocked") << QString("TARGET_BLOCKED");
    }
    void lateCheckCannotFinishDispatchedWrite()
    {
        QFETCH(QString, status);
        FocusCheckBridge bridge;
        bridge.hold = true;
        bridge.holdCommit = true;
        auto bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, "late-poll-bridge");
        QVERIFY(bus.registerService("org.deepin.AISelection.FcitxBridge1"));
        const auto unregister = qScopeGuard([&] {
            bus.unregisterObject("/org/deepin/AISelection/FcitxBridge1");
            bus.unregisterService("org.deepin.AISelection.FcitxBridge1");
            QDBusConnection::disconnectFromBus("late-poll-bridge");
        });
        QVERIFY(bus.registerObject("/org/deepin/AISelection/FcitxBridge1", &bridge, QDBusConnection::ExportAllSlots));
        bool captured = false;
        agent_->fcitxWriter_.capture("poll-selection", "synthetic-host", [&](bool available) { captured = available; });
        QTRY_VERIFY(captured);
        prepareWriteTarget();
        agent_->commitFcitx({{"transaction_id", "late-check-transaction"}, {"session_generation", agent_->session_},
            {"selection_id", agent_->writeSelection_}, {"text", "synthetic-result"}});
        QTRY_COMPARE(bridge.checks, 1);
        agent_->pollFcitx();
        QTRY_COMPARE(bridge.checks, 2);
        QVERIFY(bus.send(bridge.pendingChecks.at(0).createReply(QVariant("READY"))));
        QTRY_COMPARE(bridge.commits, 1);
        QVERIFY(agent_->fcitxDispatched_);
        QVERIFY(bus.send(bridge.pendingChecks.at(1).createReply(QVariant(status))));
        QTest::qWait(120);
        QCOMPARE(agent_->writeTransaction_, QStringLiteral("late-check-transaction"));
        QVERIFY(agent_->fcitxDispatched_);
        QCOMPARE(bridge.checks, 2);
        QCOMPARE(bridge.commits, 1);
        QCOMPARE(count("FcitxOutcome"), 0);
        QVERIFY(bus.send(bridge.pendingCommit.createReply(QVariant("COMMIT_SENT"))));
        QTRY_COMPARE(count("FcitxOutcome"), 1);
        QCOMPARE(payload("FcitxOutcome").value("code").toString(), QStringLiteral("COMMIT_SENT"));
    }
    void schedulingReplacesRetryAndActuallyRuns()
    {
        agent_->debounce_.start(1000);
        QSignalSpy timeouts(&agent_->debounce_, &QTimer::timeout);
        QVERIFY(freshRevision());
        dispatchWake();
        QVERIFY(agent_->primaryWakePending_);
        QVERIFY(agent_->debounce_.isActive());
        QCOMPARE(agent_->debounce_.interval(), 0);
        QTRY_VERIFY_WITH_TIMEOUT(agent_->readPending_, 200);
        QCOMPARE(timeouts.size(), 1);
        QVERIFY(!agent_->primaryWakePending_);
    }
    void sourceFailureDiagnostics_data()
    {
        QTest::addColumn<QString>("condition");
        QTest::addColumn<QString>("code");
        QTest::newRow("valid") << "valid" << "SOURCE_CURRENT";
        QTest::newRow("identity") << "identity" << "SOURCE_BINDING_INVALID";
        QTest::newRow("hidden") << "hidden" << "SOURCE_HIDDEN";
        QTest::newRow("host") << "host" << "SOURCE_HOST_CHANGED";
    }
    void sourceFailureDiagnostics()
    {
        QFETCH(QString, condition);
        QFETCH(QString, code);
        if (condition == "identity") agent_->selectionSource_->clear();
        if (condition == "hidden") agent_->hidden_.insert(agent_->pressed_.executable);
        if (condition == "host") {
            const quint32 none = 0;
            xcb_change_property(agent_->x11_, XCB_PROP_MODE_REPLACE, agent_->root_, agent_->activeAtom_, XCB_ATOM_WINDOW, 32, 1, &none);
            std::free(xcb_get_input_focus_reply(agent_->x11_, xcb_get_input_focus(agent_->x11_), nullptr));
        }
        auto *temporary = std::tmpfile();
        QVERIFY(temporary);
        const int saved = dup(STDERR_FILENO);
        QVERIFY(saved >= 0);
        const auto previousLevel = Log::level();
        const auto restore = qScopeGuard([&] { dup2(saved, STDERR_FILENO); close(saved); std::fclose(temporary); Log::setLevel(previousLevel); });
        QVERIFY(dup2(fileno(temporary), STDERR_FILENO) >= 0);
        Log::setLevel(Log::Level::Debug);
        QCOMPARE(agent_->readSourceCurrent(), condition == "valid");
        std::fflush(temporary);
        std::rewind(temporary);
        QFile captured;
        QVERIFY(captured.open(fileno(temporary), QIODevice::ReadOnly));
        const auto record = QJsonDocument::fromJson(captured.readAll()).object();
        QCOMPARE(record.value("event").toString(), QStringLiteral("capture.source.check"));
        QCOMPARE(record.value("code").toString(), code);
        QCOMPARE(record.value("success").toBool(), condition == "valid");
        QVERIFY(record.value("elapsed_ms").isDouble());
        QVERIFY(record.value("elapsed_ms").toDouble() >= 0);
        QVERIFY(!record.contains("text") && !record.contains("window") && !record.contains("executable"));
    }
    void freshnessAndPhaseGuards_data()
    {
        QTest::addColumn<QString>("guard");
        for (const auto &guard : {"not-released", "disabled", "no-candidate", "deadline", "wrong-pid", "stale", "primary-pending"})
            QTest::newRow(guard) << QString::fromLatin1(guard);
    }
    void freshnessAndPhaseGuards()
    {
        QFETCH(QString, guard);
        QVERIFY(freshRevision());
        if (guard == "not-released") agent_->released_ = false;
        if (guard == "disabled") agent_->enabled_ = false;
        if (guard == "no-candidate") agent_->candidate_.clear();
        if (guard == "deadline") agent_->captureDeadline_ = Accessibility::monotonicMs();
        if (guard == "wrong-pid") agent_->pressed_.pid = std::numeric_limits<qint64>::max();
        if (guard == "stale") agent_->primarySelection_->arm();
        if (guard == "primary-pending") agent_->primaryPending_ = true;
        dispatchWake();
        QVERIFY(!agent_->primaryWakePending_);
        QVERIFY(!agent_->debounce_.isActive());
        QVERIFY(!agent_->readPending_);
        QCOMPARE(count("SelectionReady"), 0);
    }
    void pendingReadCoalescesAndPolicyBlockedIsTerminal_data()
    {
        QTest::addColumn<bool>("blocked");
        QTest::newRow("retry-after-pending") << false;
        QTest::newRow("policy-blocked") << true;
    }
    void pendingReadCoalescesAndPolicyBlockedIsTerminal()
    {
        QFETCH(bool, blocked);
        agent_->debounce_.start(0);
        QTRY_VERIFY_WITH_TIMEOUT(agent_->readPending_, 200);
        QSignalSpy timeouts(&agent_->debounce_, &QTimer::timeout);
        QVERIFY(freshRevision());
        QVERIFY(freshRevision());
        dispatchWake();
        QVERIFY(agent_->readPending_);
        QVERIFY(agent_->primaryWakePending_);
        QVERIFY(!agent_->debounce_.isActive());
        QVERIFY(!agent_->primaryPending_);
        if (blocked) {
            completeRead(agent_->candidate_, {{"error", "POLICY_BLOCKED"}});
            QVERIFY(agent_->candidate_.isEmpty());
            QVERIFY(!agent_->released_ && !agent_->readPending_ && !agent_->primaryPending_ && !agent_->primaryWakePending_);
            QVERIFY(!agent_->debounce_.isActive());
            QTRY_COMPARE(count("SelectionRejected"), 1);
            QCOMPARE(payload("SelectionRejected").value("error").toString(), QStringLiteral("POLICY_BLOCKED"));
            dispatchWake();
            QCOMPARE(timeouts.size(), 0);
            QCOMPARE(count("SelectionReady"), 0);
        } else {
            agent_->primaryCompatibility_ = false;
            completeRead(agent_->candidate_, {{"error", "SELECTION_NOT_FRESH"}});
            QCOMPARE(agent_->debounce_.interval(), 0);
            QTRY_VERIFY_WITH_TIMEOUT(agent_->readPending_, 200);
            QCOMPARE(timeouts.size(), 1);
            QVERIFY(!agent_->primaryWakePending_);
            QCOMPARE(count("SelectionReady"), 0);
        }
    }
    void queuedWakeCannotSurviveInvalidation_data()
    {
        QTest::addColumn<QString>("guard");
        QTest::addColumn<bool>("scheduled");
        QTest::addColumn<bool>("experiment");
        QTest::addColumn<bool>("writer");
        for (const auto &guard : {"cancel", "policy", "source", "lock"}) {
            for (int mode = 0; mode < 3; ++mode) {
                const auto prefix = QString(guard) + (mode == 1 ? "-uos" : mode == 2 ? "-writer" : "-default");
                QTest::newRow(qPrintable(prefix + "-queued")) << QString::fromLatin1(guard) << false << (mode == 1) << (mode == 2);
                QTest::newRow(qPrintable(prefix + "-scheduled")) << QString::fromLatin1(guard) << true << (mode == 1) << (mode == 2);
            }
        }
    }
    void queuedWakeCannotSurviveInvalidation()
    {
        QFETCH(QString, guard);
        QFETCH(bool, scheduled);
        QFETCH(bool, experiment);
        QFETCH(bool, writer);
        agent_->uosCompatibilityExperiment_ = experiment;
        agent_->wpsWriterPrimary_ = writer;
        const auto candidate = agent_->candidate_;
        QVERIFY(freshRevision());
        if (scheduled) dispatchWake();
        if (guard == "cancel") {
            emit agent_->channel_.messageReceived(envelope("CancelRead", agent_->generation_,
                {{"candidate_id", candidate}, {"session_generation", agent_->session_}}));
        } else if (guard == "policy") {
            agent_->policy(envelope("PolicyUpdate", agent_->generation_, {{"enabled", false}, {"session_generation", "next-session"}}));
        } else if (guard == "lock") {
            agent_->lockedChanged(true);
        } else {
            xcb_unmap_window(agent_->x11_, source_);
            std::free(xcb_get_input_focus_reply(agent_->x11_, xcb_get_input_focus(agent_->x11_), nullptr));
            agent_->drainXEvents();
        }
        dispatchWake();
        completeRead(candidate, {{"text", "must-not-revive"}, {"selection_id", "old-selection"}});
        QCoreApplication::processEvents();
        QVERIFY(agent_->candidate_.isEmpty());
        QVERIFY(!agent_->wpsWriterPrimary_);
        QVERIFY(!agent_->released_ && !agent_->readPending_ && !agent_->primaryPending_ && !agent_->primaryWakePending_);
        QVERIFY(!agent_->debounce_.isActive());
        QCOMPARE(count("SelectionReady"), 0);
    }
    void completedSelectionDoesNotWakeAgain()
    {
        agent_->debounce_.start(0);
        QTRY_VERIFY_WITH_TIMEOUT(agent_->readPending_, 200);
        QVERIFY(freshRevision());
        completeRead(agent_->candidate_, {{"text", "synthetic-ready"}, {"selection_id", "ready-selection"},
            {"capture_method", "atspi"}, {"privacy_verified", true}, {"read_only", true}});
        dispatchWake();
        QTRY_COMPARE(count("SelectionReady"), 1);
        QVERIFY(freshRevision());
        dispatchWake();
        QCoreApplication::processEvents();
        QCOMPARE(count("SelectionReady"), 1);
        QCOMPARE(payload("SelectionReady").value("candidate_id").toString(), QStringLiteral("wake-candidate"));
        QCOMPARE(payload("SelectionReady").value("session_generation").toString(), QStringLiteral("wake-session"));
        QVERIFY(!agent_->released_ && !agent_->primaryWakePending_ && !agent_->readPending_);
        QVERIFY(!agent_->debounce_.isActive());
    }
    void oldCaptureCannotClearNewReadPending()
    {
        const auto oldCandidate = agent_->candidate_;
        emit agent_->channel_.messageReceived(envelope("CancelRead", agent_->generation_,
            {{"candidate_id", oldCandidate}, {"session_generation", agent_->session_}}));
        agent_->candidate_ = "next-candidate";
        agent_->released_ = true;
        agent_->readPending_ = true;
        completeRead(oldCandidate, {{"error", "POLICY_BLOCKED"}});
        QVERIFY(agent_->readPending_);
        QCOMPARE(agent_->candidate_, QStringLiteral("next-candidate"));
        QCOMPARE(count("SelectionRejected"), 0);
        QCOMPARE(count("SelectionReady"), 0);
    }
    void primaryInFlightDoesNotRestartAndOldReplyIsRejected()
    {
        QVERIFY(freshRevision());
        dispatchWake();
        agent_->debounce_.stop();
        QCOMPARE(::kill(fixture_.processId(), SIGSTOP), 0);
        agent_->requestPrimary(agent_->candidate_, false);
        QVERIFY(agent_->primaryPending_);
        QVERIFY(agent_->primaryTimeout_.isActive());
        const auto timerId = agent_->primaryTimeout_.timerId();
        QVERIFY(freshRevision());
        dispatchWake();
        QVERIFY(!agent_->debounce_.isActive());
        QCOMPARE(agent_->primaryTimeout_.timerId(), timerId);
        QVERIFY(agent_->primaryPending_);
        QCOMPARE(::kill(fixture_.processId(), SIGCONT), 0);
        QTRY_VERIFY_WITH_TIMEOUT((agent_->drainXEvents(), count("SelectionRejected") == 1), 1000);
        QCOMPARE(count("SelectionReady"), 0);
        QVERIFY(agent_->candidate_.isEmpty());
        QVERIFY(!agent_->primaryPending_);
    }
    void uosPrimaryReadsWithoutAccessibilityAndCannotWrite_data()
    {
        QTest::addColumn<bool>("writer");
        QTest::newRow("uos-experiment") << false;
        QTest::newRow("normal-writer") << true;
    }
    void uosPrimaryReadsWithoutAccessibilityAndCannotWrite()
    {
        QFETCH(bool, writer);
        agent_->uosCompatibilityExperiment_ = !writer;
        agent_->wpsWriterPrimary_ = writer;
        agent_->fcitxEnabled_ = true;
        agent_->lockKnown_ = true;
        agent_->locked_ = false;
        QSignalSpy captures(&agent_->accessibility_, &Accessibility::captured);
        QSignalSpy timeouts(&agent_->debounce_, &QTimer::timeout);
        QVERIFY(freshRevision());
        dispatchWake();
        QTRY_COMPARE_WITH_TIMEOUT(timeouts.size(), 1, 200);
        QVERIFY2(!agent_->readPending_, "UOS PRIMARY must not wait for accessibility_.captured");
        QTRY_COMPARE_WITH_TIMEOUT((agent_->drainXEvents(), count("SelectionReady")), 1, 1000);
        QCOMPARE(captures.size(), 0);
        const auto ready = payload("SelectionReady");
        QCOMPARE(ready.value("text").toString(), QStringLiteral("SAFE_PRIMARY 中文 terminal/browser synthetic text"));
        QCOMPARE(ready.value("candidate_id").toString(), QStringLiteral("wake-candidate"));
        QCOMPARE(ready.value("session_generation").toString(), QStringLiteral("wake-session"));
        QCOMPARE(ready.value("source_window").toDouble(), double(source_));
        QCOMPARE(ready.value("capture_method").toString(), QStringLiteral("primary-compat"));
        QCOMPARE(ready.value("privacy_verified"), QJsonValue(false));
        QCOMPARE(ready.value("read_only"), QJsonValue(true));
        QCOMPARE(ready.value("write_capability").toString(), QStringLiteral("unsupported"));
        QCOMPARE(ready.value("capture_route").toString(), writer ? QStringLiteral("wps-writer-primary") : QString());
        QVERIFY(agent_->writeSelection_.isEmpty());
        QVERIFY(agent_->writeTransaction_.isEmpty());
        QCOMPARE(count("FcitxCapability"), 0);
        auto writable = ready;
        writable.insert("read_only", false);
        agent_->captureWriteTarget(writable);
        QVERIFY(agent_->writeSelection_.isEmpty());
        agent_->writeSource_ = agent_->pressed_;
        agent_->writeSelection_ = ready.value("selection_id").toString();
        agent_->writeCompatibility_ = writer;
        QVERIFY(!agent_->writeSourceAlive());
        emit agent_->channel_.messageReceived(envelope("FcitxCommit", agent_->generation_,
            {{"transaction_id", "uos-no-write"}, {"selection_id", ready.value("selection_id")},
                {"session_generation", agent_->session_}, {"text", "synthetic replacement"}}));
        QTRY_COMPARE(count("FcitxOutcome"), 1);
        QCOMPARE(payload("FcitxOutcome").value("code").toString(), QStringLiteral("WRITE_REJECTED"));
        QVERIFY(agent_->writeTransaction_.isEmpty());
        QVERIFY(!agent_->fcitxDispatched_);
    }
    void uosActiveWindowNoneBeforeReadKeepsOriginalSource_data()
    {
        uosPrimaryReadsWithoutAccessibilityAndCannotWrite_data();
    }
    void uosActiveWindowNoneBeforeReadKeepsOriginalSource()
    {
        QFETCH(bool, writer);
        agent_->uosCompatibilityExperiment_ = !writer;
        agent_->wpsWriterPrimary_ = writer;
        const auto candidate = agent_->candidate_;
        const auto original = agent_->pressed_;
        QVERIFY(freshRevision());
        clearActiveWindow();
        QVERIFY(agent_->selectionSource_->valid());
        QVERIFY2(agent_->readSourceCurrent(), "An active-window-only change must not reject the bound UOS source");
        QCOMPARE(agent_->candidate_, candidate);
        QCOMPARE(agent_->pressed_.window, original.window);
        QCOMPARE(agent_->pressed_.pid, original.pid);
        dispatchWake();
        QTRY_COMPARE_WITH_TIMEOUT((agent_->drainXEvents(), count("SelectionReady")), 1, 1000);
        QCOMPARE(count("TargetInvalidated"), 0);
        QCOMPARE(payload("SelectionReady").value("source_window").toDouble(), double(source_));
        QVERIFY(!agent_->readPending_);
    }
    void uosFrozenPrimarySurvivesOnlyActiveWindowChange_data()
    {
        uosPrimaryReadsWithoutAccessibilityAndCannotWrite_data();
    }
    void uosFrozenPrimarySurvivesOnlyActiveWindowChange()
    {
        QFETCH(bool, writer);
        agent_->uosCompatibilityExperiment_ = !writer;
        agent_->wpsWriterPrimary_ = writer;
        const auto candidate = agent_->candidate_;
        QVERIFY(freshRevision());
        agent_->requestPrimary(candidate, false, true);
        QTRY_COMPARE_WITH_TIMEOUT((agent_->drainXEvents(), count("SelectionReady")), 1, 1000);
        const auto ready = payload("SelectionReady");
        QSignalSpy timeouts(&agent_->debounce_, &QTimer::timeout);
        clearActiveWindow();
        QCoreApplication::processEvents();
        QCOMPARE(count("TargetInvalidated"), 0);
        QCOMPARE(agent_->candidate_, candidate);
        QCOMPARE(agent_->sourceWindow_, source_);
        QVERIFY(agent_->readSourceCurrent());
        QVERIFY(freshRevision());
        dispatchWake();
        QCoreApplication::processEvents();
        agent_->drainXEvents();
        QCOMPARE(count("SelectionReady"), 1);
        QCOMPARE(payload("SelectionReady"), ready);
        QCOMPARE(timeouts.size(), 0);
        QVERIFY(!agent_->released_ && !agent_->readPending_ && !agent_->primaryPending_ && !agent_->primaryWakePending_);
        QVERIFY(!agent_->debounce_.isActive());
    }
    void strictModesStillRejectActiveWindowChange_data()
    {
        QTest::addColumn<bool>("experiment");
        QTest::addColumn<bool>("compatibility");
        QTest::addColumn<bool>("writer");
        QTest::newRow("default") << false << true << false;
        QTest::newRow("experiment-with-compatibility-off") << true << false << false;
        QTest::newRow("writer-with-compatibility-off") << false << false << true;
        QTest::newRow("strict") << false << false << false;
    }
    void strictModesStillRejectActiveWindowChange()
    {
        QFETCH(bool, experiment);
        QFETCH(bool, compatibility);
        QFETCH(bool, writer);
        QVERIFY(!agent_->uosCompatibilityExperiment_);
        agent_->uosCompatibilityExperiment_ = experiment;
        agent_->wpsWriterPrimary_ = writer;
        agent_->primaryCompatibility_ = compatibility;
        QVERIFY(agent_->readSourceCurrent());
        QVERIFY(freshRevision());
        clearActiveWindow();
        QVERIFY(!agent_->readSourceCurrent());
        dispatchWake();
        QCoreApplication::processEvents();
        QTRY_COMPARE(count("TargetInvalidated"), 1);
        QVERIFY(agent_->candidate_.isEmpty());
        QCOMPARE(count("SelectionReady"), 0);
        QVERIFY(!agent_->debounce_.isActive());
    }
    void uosPrimaryAndReleaseJoinWithoutDragRead_data()
    {
        QTest::addColumn<bool>("ownerFirst");
        QTest::addColumn<bool>("writer");
        QTest::newRow("uos-owner-before-release") << true << false;
        QTest::newRow("uos-release-before-owner") << false << false;
        QTest::newRow("writer-owner-before-release") << true << true;
        QTest::newRow("writer-release-before-owner") << false << true;
    }
    void uosPrimaryAndReleaseJoinWithoutDragRead()
    {
        QFETCH(bool, ownerFirst);
        QFETCH(bool, writer);
        agent_->uosCompatibilityExperiment_ = !writer;
        agent_->wpsWriterPrimary_ = writer;
        agent_->released_ = false;
        QSignalSpy timeouts(&agent_->debounce_, &QTimer::timeout);
        if (ownerFirst) {
            QVERIFY(freshRevision());
            dispatchWake();
            QCoreApplication::processEvents();
            agent_->drainXEvents();
            QCOMPARE(timeouts.size(), 0);
            QVERIFY(!agent_->readPending_ && !agent_->primaryPending_);
            QCOMPARE(count("SelectionReady"), 0);
            QVERIFY(!agent_->debounce_.isActive());
        }
        const auto releasedAt = Accessibility::monotonicMs();
        agent_->x11ButtonRelease(1, 900, 650, 0, releasedAt);
        QCOMPARE(agent_->captureDeadline_, releasedAt + 1200);
        QVERIFY(agent_->released_);
        if (agent_->debounce_.isActive()) QCOMPARE(agent_->debounce_.interval(), 0);
        if (!ownerFirst) {
            QCoreApplication::processEvents();
            agent_->drainXEvents();
            QVERIFY(!agent_->readPending_ && !agent_->primaryPending_);
            QCOMPARE(count("SelectionReady"), 0);
            QVERIFY(freshRevision());
            dispatchWake();
        }
        QVERIFY(agent_->debounce_.isActive());
        QCOMPARE(agent_->debounce_.interval(), 0);
        QTRY_COMPARE_WITH_TIMEOUT((agent_->drainXEvents(), count("SelectionReady")), 1, 1000);
        QCOMPARE(agent_->captureDeadline_, releasedAt + 1200);
        QVERIFY(!agent_->readPending_ && !agent_->primaryPending_);
    }
    void uosLatePrimaryCannotReviveInvalidatedCapture_data()
    {
        QTest::addColumn<QString>("guard");
        QTest::addColumn<bool>("writer");
        for (const auto &guard : {"cancel", "hidden", "unmap", "old-revision", "deadline"}) {
            QTest::newRow(qPrintable(QString(guard) + "-uos")) << QString::fromLatin1(guard) << false;
            QTest::newRow(qPrintable(QString(guard) + "-writer")) << QString::fromLatin1(guard) << true;
        }
    }
    void uosLatePrimaryCannotReviveInvalidatedCapture()
    {
        QFETCH(QString, guard);
        QFETCH(bool, writer);
        agent_->uosCompatibilityExperiment_ = !writer;
        agent_->wpsWriterPrimary_ = writer;
        const auto candidate = agent_->candidate_;
        QVERIFY(freshRevision());
        dispatchWake();
        agent_->debounce_.stop();
        QCOMPARE(::kill(fixture_.processId(), SIGSTOP), 0);
        agent_->requestPrimary(candidate, false, true);
        QVERIFY(agent_->primaryPending_);
        QVERIFY(agent_->primaryTimeout_.isActive());
        if (guard == "cancel") {
            emit agent_->channel_.messageReceived(envelope("CancelRead", agent_->generation_,
                {{"candidate_id", candidate}, {"session_generation", agent_->session_}}));
        } else if (guard == "hidden") {
            agent_->hidden_.insert(agent_->pressed_.executable);
        } else if (guard == "unmap") {
            xcb_unmap_window(agent_->x11_, source_);
            std::free(xcb_get_input_focus_reply(agent_->x11_, xcb_get_input_focus(agent_->x11_), nullptr));
            agent_->drainXEvents();
        } else if (guard == "old-revision") {
            const auto timer = agent_->primaryTimeout_.timerId();
            QVERIFY(freshRevision());
            dispatchWake();
            QCOMPARE(agent_->primaryTimeout_.timerId(), timer);
            QVERIFY(!agent_->debounce_.isActive());
        } else {
            agent_->captureDeadline_ = Accessibility::monotonicMs();
        }
        QCOMPARE(::kill(fixture_.processId(), SIGCONT), 0);
        QTRY_VERIFY_WITH_TIMEOUT((agent_->drainXEvents(), agent_->candidate_.isEmpty()), 1000);
        dispatchWake();
        completeRead(candidate, {{"text", "synthetic-late-must-not-revive"}, {"selection_id", "uos-old-selection"}});
        QCoreApplication::processEvents();
        agent_->drainXEvents();
        QVERIFY(agent_->candidate_.isEmpty());
        QCOMPARE(count("SelectionReady"), 0);
        QVERIFY(!agent_->released_ && !agent_->readPending_ && !agent_->primaryPending_ && !agent_->primaryWakePending_);
        QVERIFY(!agent_->debounce_.isActive() && !agent_->primaryTimeout_.isActive());
    }
    void cleanupTestCase()
    {
        if (fixture_.state() == QProcess::Running) {
            ::kill(fixture_.processId(), SIGCONT);
            fixture_.terminate();
            if (!fixture_.waitForFinished(2000)) { fixture_.kill(); fixture_.waitForFinished(2000); }
        }
    }
};
}
QTEST_GUILESS_MAIN(Selection::AgentWakeTests)
#include "agent_wake_tests.moc"
