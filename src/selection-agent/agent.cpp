#include "agent.h"
#include "diagnostics/logging.h"
#include "domain/contracts.h"
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QDBusVariant>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QRegularExpression>
#include <cstring>
#include <QUuid>
#include <QSocketNotifier>
#include <xcb/xcb.h>
#include <unistd.h>

namespace Selection {
static const QString Service = "com.deepin.api.XEventMonitor";
static const QString Path = "/com/deepin/api/XEventMonitor";
Agent::Agent(qintptr descriptor, bool diagnosticOnly, const QString &selectionBackend, QObject *parent, bool uosCompatibilityExperiment)
    : QObject(parent), channel_(descriptor), generation_(QUuid::createUuid().toString(QUuid::WithoutBraces)), diagnosticOnly_(diagnosticOnly), uosCompatibilityExperiment_(uosCompatibilityExperiment), selectionBackend_(selectionBackend)
{
    if (uosCompatibilityExperiment_)
        Log::write(Log::Level::Info, "capture.experiment", {{"code", "UOS_PRIMARY_READ_ONLY"}});
    connect(&channel_, &Channel::failed, this, [] { QCoreApplication::exit(2); });
    connect(&channel_, &Channel::messageReceived, this, [this](const QJsonObject &message) {
        const auto type = message.value("type").toString();
        if (type == "Hello") { send("Hello", {{"protocol", 1}, {"capture", "atspi"}, {"write", false}}); return; }
        if (message.value("agent_generation").toString() != generation_) return;
        if (type == "LoggingUpdate") {
            Log::Level requested;
            if (Log::parseLevel(message.value("payload").toObject().value("level").toString(), requested)) {
                if (requested == Log::Level::Off) Log::write(Log::Level::Info, "logging.disabled");
                Log::setLevel(requested);
                Log::write(Log::Level::Info, "logging.enabled");
            }
        }
        else if (type == "InternalWindows") {
            internalWindows_.clear();
            const auto windows = message.value("payload").toObject().value("windows").toArray();
            for (const auto &window : windows) if (window.toDouble() > 0 && internalWindows_.size() < 128) internalWindows_.insert(quint32(window.toDouble()));
        }
        else if (type == "PolicyUpdate") policy(message);
        else if (type == "FcitxCommit") commitFcitx(message.value("payload").toObject());
        else if (type == "CancelFcitx") {
            const auto payload = message.value("payload").toObject();
            if (payload.value("session_generation").toString() == session_
                && payload.value("selection_id").toString() == writeSelection_) cancelFcitx();
        }
        else if (type == "CancelRead") {
            const auto payload = message.value("payload").toObject();
            if (payload.value("candidate_id").toString() == candidate_ && payload.value("session_generation").toString() == session_) {
                debounce_.stop();
                accessibility_.cancelCapture();
                primaryTimeout_.stop();
                if (primarySelection_) primarySelection_->cancel();
                candidate_.clear();
                wpsWriterPrimary_ = false;
                released_ = readPending_ = primaryPending_ = primaryWakePending_ = false;
                pressed_ = {};
                if (selectionSource_) selectionSource_->clear();
                cancelFcitx();
            }
        }
        else if (type == "Shutdown") QCoreApplication::quit();
        else if (type == "PrepareWrite" || type == "CommitWrite") send("WriteOutcome", {{"status", "RejectedNoChange"}, {"error", "ADAPTER_NOT_CERTIFIED"}});
    });
    debounce_.setSingleShot(true);
    debounce_.setInterval(60);
    connect(&debounce_, &QTimer::timeout, this, [this] {
        const auto dispatchedAt = Accessibility::monotonicMs();
        Log::write(Log::Level::Debug, "capture.read.dispatch");
        drainXEvents();
        Log::write(Log::Level::Debug, "capture.read.drained", {{"elapsed_ms", double(Accessibility::monotonicMs() - dispatchedAt)}});
        if (!enabled_ || candidate_.isEmpty()) {
            Log::write(Log::Level::Debug, "capture.read.ignored", {{"code", "CANDIDATE_STALE"}}); return;
        }
        if (!released_ || readPending_ || primaryPending_) return;
        if (!readSourceCurrent()) { invalidate("TargetInvalidated"); return; }
        if (Accessibility::monotonicMs() >= captureDeadline_) { rejectSelection("CAPTURE_TIMEOUT"); return; }
        Log::write(Log::Level::Debug, "capture.read.start");
        const bool primaryFresh = primarySelection_ && primarySelection_->freshFor(pressed_.pid, pressedAt_);
        Log::write(Log::Level::Debug, "capture.primary.freshness", {{"available", primaryFresh},
            {"code", primarySelection_ ? primarySelection_->freshnessStatus(pressed_.pid, pressedAt_) : "PRIMARY_UNAVAILABLE"}});
        if (primaryFirst()) {
            primaryWakePending_ = false;
            if (primaryFresh) requestPrimary(candidate_, false, true);
            else debounce_.start(80);
            return;
        }
        readPending_ = true;
        primaryWakePending_ = false;
        accessibility_.capture(pressed_.pid, pressedAt_, candidate_, horizontal_, vertical_, primaryFresh);
    });
    connect(&accessibility_, &Accessibility::initialized, this, [this](bool available) {
        Log::write(available ? Log::Level::Info : Log::Level::Error, "capture.atspi.ready", {{"available", available}});
        available_ = available;
        accessibility_.setEnabled(enabled_);
        send("Capabilities", {{"atspi", available}, {"write", false}});
    });
    connect(&accessibility_, &Accessibility::captured, this, [this](const QString &candidate, QJsonObject result) {
        if (!enabled_ || candidate_.isEmpty() || candidate != candidate_) return;
        readPending_ = false;
        if (!readSourceCurrent()) { invalidate("TargetInvalidated"); return; }
        if (Accessibility::monotonicMs() >= captureDeadline_) { rejectSelection("CAPTURE_TIMEOUT"); return; }
        if (result.value("primary_safe").toBool()) {
            requestPrimary(candidate, true, result.value("read_only").toBool(true));
            return;
        }
        if (result.contains("error")) {
            const auto code = result.value("error").toString();
            if (primaryCompatibility_ && mayUsePrimaryCompatibility(code) && primarySelection_
                && primarySelection_->freshFor(pressed_.pid, pressedAt_)) {
                Log::write(Log::Level::Debug, "capture.primary.compatibility", {{"code", code}});
                requestPrimary(candidate, false);
                return;
            }
            if ((code == "SELECTION_NOT_FRESH" || code == "SELECT_UNAVAILABLE" || code == "SELECTION_RANGE_UNSUPPORTED" || code == "SELECTION_CHANGED")
                || (primaryCompatibility_ && mayUsePrimaryCompatibility(code))) {
                if (Accessibility::monotonicMs() >= captureDeadline_) { rejectSelection("CAPTURE_TIMEOUT"); return; }
                Log::write(Log::Level::Debug, "capture.read.wait", {{"code", code}});
                debounce_.start(primaryWakePending_ ? 0 : 80);
                return;
            }
            rejectSelection(code);
            return;
        }
        finishSelection(result);
    });
    if (!diagnosticOnly_) {
        initializeDesktopGuards();
        if (x11_ && root_) {
            primarySelection_ = std::make_unique<PrimarySelection>(x11_, root_);
            selectionSource_ = std::make_unique<X11SelectionSource>(x11_, root_);
            connect(primarySelection_.get(), &PrimarySelection::ownerChanged, this, &Agent::wakePrimary, Qt::QueuedConnection);
        }
        accessibility_.start();
        if (selectionBackend_ == "x11") {
            x11Gesture_ = std::make_unique<X11GestureSource>();
            connect(x11Gesture_.get(), &X11GestureSource::monitorReady, this, [this](bool available) {
                Log::write(available ? Log::Level::Info : Log::Level::Error, "capture.monitor.ready",
                           {{"code", available ? "XRECORD_READY" : "XRECORD_UNAVAILABLE"}, {"available", available}});
                send("Capabilities", {{"x11_gesture", available}, {"selection_backend", "x11"}});
                if (!available) {
                    invalidate("TargetInvalidated");
                    selectionBackend_ = "dde";
                    Log::write(Log::Level::Info, "capture.monitor.fallback", {{"code", "DDE_FALLBACK"}});
                    if (enabled_) registerMonitor();
                }
            });
            connect(x11Gesture_.get(), &X11GestureSource::buttonPress, this, &Agent::x11ButtonPress, Qt::QueuedConnection);
            connect(x11Gesture_.get(), &X11GestureSource::buttonRelease, this, &Agent::x11ButtonRelease, Qt::QueuedConnection);
            connect(x11Gesture_.get(), &X11GestureSource::escapePressed, this, [this] {
                if (enabled_) invalidate("OverlayDismissed");
            }, Qt::QueuedConnection);
            x11Gesture_->start();
        }
    }
    primaryTimeout_.setSingleShot(true);
    connect(&primaryTimeout_, &QTimer::timeout, this, [this] {
        if (primarySelection_) primarySelection_->cancel();
        Log::write(Log::Level::Debug, "capture.rejected", {{"code", "PRIMARY_TIMEOUT"}});
        send("SelectionRejected", {{"error", "PRIMARY_TIMEOUT"}, {"candidate_id", candidate_}, {"session_generation", session_}});
        accessibility_.cancelCapture();
        candidate_.clear();
        wpsWriterPrimary_ = false;
        released_ = readPending_ = primaryPending_ = primaryWakePending_ = false;
        pressed_ = {};
        if (selectionSource_) selectionSource_->clear();
    });
}
Agent::~Agent()
{
    if (x11Gesture_) { x11Gesture_->stopMonitoring(); x11Gesture_->wait(); }
    unregisterMonitor();
    primarySelection_.reset();
    selectionSource_.reset();
    if (x11_) xcb_disconnect(x11_);
}
void Agent::wakePrimary()
{
    if (!enabled_ || !released_ || candidate_.isEmpty() || primaryPending_
        || Accessibility::monotonicMs() >= captureDeadline_
        || !primarySelection_->freshFor(pressed_.pid, pressedAt_)) return;
    Log::write(Log::Level::Debug, "capture.primary.wakeup");
    primaryWakePending_ = true;
    if (!readPending_) debounce_.start(0);
}
void Agent::rejectSelection(const QString &code)
{
    released_ = readPending_ = primaryPending_ = primaryWakePending_ = false;
    accessibility_.cancelCapture();
    debounce_.stop();
    primaryTimeout_.stop();
    if (primarySelection_) primarySelection_->cancel();
    Log::write(Log::Level::Debug, "capture.rejected", {{"code", code}});
    send("SelectionRejected", {{"error", code}, {"candidate_id", candidate_}, {"session_generation", session_}});
    candidate_.clear();
    wpsWriterPrimary_ = false;
    pressed_ = {};
    if (selectionSource_) selectionSource_->clear();
}
void Agent::finishSelection(const QJsonObject &captured)
{
    released_ = readPending_ = primaryPending_ = primaryWakePending_ = false;
    debounce_.stop();
    accessibility_.cancelCapture();
    auto result = captured;
    if (wpsWriterPrimary_) result.insert("capture_route", "wps-writer-primary");
    result.insert("x", horizontal_);
    result.insert("y", vertical_);
    result.insert("executable", pressed_.executable);
    result.insert("pid_start_time", pressed_.startTime);
    const auto hostWindow = selectionSource_ && selectionSource_->embedded() ? selectionSource_->host().window : pressed_.window;
    result.insert("source_window", double(hostWindow));
    result.insert("capture_window", double(pressed_.window));
    result.insert("session_generation", session_);
    result.insert("candidate_id", candidate_);
    sourceWindow_ = hostWindow;
    Log::write(Log::Level::Debug, "capture.ready", {{"method", result.value("capture_method").toString()}});
    send("SelectionReady", result);
    captureWriteTarget(result);
}
void Agent::captureWriteTarget(const QJsonObject &snapshot)
{
    cancelFcitx();
    const bool readOnly = snapshot.value("read_only").toBool();
    const bool embedded = selectionSource_ && selectionSource_->embedded();
    const bool wpsWriterMatch = selectionSource_ && selectionSource_->wpsWriter();
    const bool compatibility = wpsWriterPrimary_ && wpsWriterMatch && readOnly;
    const bool terminalSource = pressed_.executable.contains("terminal", Qt::CaseInsensitive);
    QString blockReason;
    if (uosCompatibilityExperiment_) blockReason = "EXPERIMENT_MODE";
    else if (!fcitxEnabled_) blockReason = "FCITX_DISABLED";
    else if (wpsWriterPrimary_ && !compatibility) blockReason = "WRITER_ROUTE_INVALID";
    else if (embedded && !compatibility) blockReason = "EMBEDDED_NOT_COMPATIBLE";
    else if (readOnly && !compatibility) blockReason = "READ_ONLY_NOT_COMPATIBLE";
    else if (terminalSource) blockReason = "TERMINAL_SOURCE";
    const bool blocked = !blockReason.isEmpty();
    Log::write(Log::Level::Debug, "writeback.target.check", {{
        {"compatibility_route", wpsWriterPrimary_}, {"wps_writer_match", wpsWriterMatch},
        {"read_only", readOnly}, {"fcitx_enabled", fcitxEnabled_}, {"embedded", embedded},
        {"blocked", blocked}, {"code", blocked ? blockReason : QStringLiteral("NONE")}}});
    if (blocked) return;
    writeCompatibility_ = compatibility;
    writeSource_ = pressed_;
    writeHost_ = compatibility ? selectionSource_->host() : pressed_;
    writeSelection_ = snapshot.value("selection_id").toString();
    writeOriginalText_ = snapshot.value("text").toString();
    const auto selection = writeSelection_;
    const auto session = session_;
    const auto ready = [this, selection, session](bool available) {
            if (writeSelection_ != selection || session_ != session || !enabled_) {
                Log::write(Log::Level::Debug, "writeback.capability.ignored", {{"code", "CALLBACK_STALE"}});
                return;
            }
            drainXEvents();
            if (writeSelection_ != selection || !writeSourceAlive()) {
                Log::write(Log::Level::Debug, "writeback.capability.ignored", {{"code", "SOURCE_INVALID_AFTER_DRAIN"}});
                return;
            }
            send("FcitxCapability", {{"selection_id", selection}, {"session_generation", session},
                {"available", available}, {"compatibility", writeCompatibility_}});
            Log::write(Log::Level::Debug, "writeback.capability", {{"available", available}});
        };
    if (compatibility) fcitxWriter_.prepareCurrent(ready);
    else fcitxWriter_.capture(writeOriginalText_, QFileInfo(pressed_.executable).fileName(), ready);
}
bool Agent::writeSourceAlive() const
{
    if (uosCompatibilityExperiment_ || !enabled_ || !fcitxEnabled_ || !lockKnown_ || locked_ || writeSelection_.isEmpty()
        || hidden_.contains(writeSource_.executable) || hidden_.contains(writeHost_.executable)
        || !x11_ || xcb_connection_has_error(x11_)) return false;
    if (property(writeSource_.window, pidAtom_) != writeSource_.pid
        || QFileInfo(QString("/proc/%1/exe").arg(writeSource_.pid)).symLinkTarget() != writeSource_.executable)
        return false;
    QFile sourceStat(QString("/proc/%1/stat").arg(writeSource_.pid));
    if (!sourceStat.open(QIODevice::ReadOnly)) return false;
    const auto sourceBytes = sourceStat.readAll();
    const auto sourceFields = sourceBytes.mid(sourceBytes.lastIndexOf(')') + 2).split(' ');
    if (sourceFields.size() <= 19 || QString::fromLatin1(sourceFields.at(19)) != writeSource_.startTime)
        return false;
    if (!writeCompatibility_) return true;
    if (!selectionSource_ || !selectionSource_->valid() || !selectionSource_->wpsWriter()
        || !selectionSource_->containsPoint(horizontal_, vertical_)) return false;
    if (writeHost_.window != selectionSource_->host().window || writeSource_.window != selectionSource_->document().window)
        return false;
    if (property(writeHost_.window, pidAtom_) != writeHost_.pid
        || QFileInfo(QString("/proc/%1/exe").arg(writeHost_.pid)).symLinkTarget() != writeHost_.executable)
        return false;
    QFile hostStat(QString("/proc/%1/stat").arg(writeHost_.pid));
    if (!hostStat.open(QIODevice::ReadOnly)) return false;
    const auto hostBytes = hostStat.readAll();
    const auto hostFields = hostBytes.mid(hostBytes.lastIndexOf(')') + 2).split(' ');
    return hostFields.size() > 19 && QString::fromLatin1(hostFields.at(19)) == writeHost_.startTime;
}
void Agent::commitFcitx(const QJsonObject &payload)
{
    const auto transaction = payload.value("transaction_id").toString();
    const auto text = payload.value("text").toString();
    if (!writeTransaction_.isEmpty()) return;
    if (transaction.isEmpty() || transaction.size() > 64) return;
    const bool sessionMatch = payload.value("session_generation").toString() == session_;
    const bool selectionMatch = payload.value("selection_id").toString() == writeSelection_;
    const bool sourceAlive = writeSourceAlive();
    const bool textValid = !text.isEmpty() && !text.contains(QChar::Null)
        && text.toUtf8().size() <= MaximumOutputBytes;
    if (!sessionMatch || !selectionMatch || !sourceAlive || !textValid) {
        QString reason;
        if (!sessionMatch) reason = "SESSION_MISMATCH";
        else if (!selectionMatch) reason = "SELECTION_MISMATCH";
        else if (!sourceAlive) reason = "SOURCE_NOT_ALIVE";
        else reason = "TEXT_INVALID";
        Log::write(Log::Level::Debug, "writeback.commit.check", {{
            {"compatibility_route", writeCompatibility_}, {"session_match", sessionMatch},
            {"selection_match", selectionMatch}, {"source_alive", sourceAlive},
            {"text_valid", textValid}, {"code", reason}}});
        send("FcitxOutcome", {{"transaction_id", transaction}, {"code", "WRITE_REJECTED"}});
        return;
    }
    drainXEvents();
    const auto active = property(root_, activeAtom_);
    if (!writeSourceAlive() || (active != writeHost_.window && !windowIsOurs(active))) {
        send("FcitxOutcome", {{"transaction_id", transaction}, {"code", "TARGET_CHANGED"}});
        cancelFcitx();
        return;
    }
    writeTransaction_ = transaction;
    writeText_ = text;
    writeStartedAt_ = Accessibility::monotonicMs();
    writeDeadline_ = writeStartedAt_ + 1500;
    writeFocusStage_.clear();
    if (active != writeHost_.window) {
        xcb_client_message_event_t event{};
        event.response_type = XCB_CLIENT_MESSAGE;
        event.format = 32;
        event.window = writeHost_.window;
        event.type = activeAtom_;
        event.data.data32[0] = 1;
        event.data.data32[1] = XCB_CURRENT_TIME;
        event.data.data32[2] = active;
        xcb_send_event(x11_, false, root_, XCB_EVENT_MASK_SUBSTRUCTURE_REDIRECT | XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY,
            reinterpret_cast<const char *>(&event));
        xcb_flush(x11_);
    }
    pollFcitx();
}
void Agent::traceFcitxFocus(const QString &stage)
{
    if (writeFocusStage_ == stage) return;
    writeFocusStage_ = stage;
    Log::write(Log::Level::Debug, "writeback.focus.wait", {{"code", stage},
        {"elapsed_ms", qMax(qint64(0), Accessibility::monotonicMs() - writeStartedAt_)}});
}
void Agent::scheduleFcitxPoll(const QString &transaction)
{
    QTimer::singleShot(50, this, [this, transaction] {
        if (writeTransaction_ == transaction) pollFcitx();
    });
}
void Agent::pollFcitx()
{
    if (writeTransaction_.isEmpty() || fcitxDispatched_) return;
    drainXEvents();
    if (writeTransaction_.isEmpty() || fcitxDispatched_) return;
    if (!writeSourceAlive()) { finishFcitx("TARGET_CHANGED"); return; }
    if (Accessibility::monotonicMs() >= writeDeadline_) { finishFcitx("FOCUS_TIMEOUT"); return; }
    const auto active = property(root_, activeAtom_);
    if (active != writeHost_.window) {
        if (!windowIsOurs(active)) { finishFcitx("TARGET_CHANGED"); return; }
        traceFcitxFocus("HOST_ACTIVE_WAIT");
        scheduleFcitxPoll(writeTransaction_);
        return;
    }
    if (writeCompatibility_) {
        traceFcitxFocus("COMMIT_DISPATCHED");
        fcitxDispatched_ = true;
        const auto transaction = writeTransaction_;
        fcitxWriter_.commitCurrent(writeOriginalText_, QFileInfo(writeSource_.executable).fileName(), writeText_,
            [this, transaction](const QString &outcome) {
                if (writeTransaction_ == transaction) finishFcitx(outcome);
            }, [this, transaction] {
                drainXEvents();
                return writeTransaction_ == transaction && writeSourceAlive()
                    && property(root_, activeAtom_) == writeHost_.window
                    && Accessibility::monotonicMs() < writeDeadline_;
            });
        return;
    }
    if (writeFocusStage_ != "ORIGINAL_IC_WAIT") traceFcitxFocus("BRIDGE_CHECK_WAIT");
    const auto transaction = writeTransaction_;
    fcitxWriter_.check([this, transaction](const QString &status) {
        if (writeTransaction_ != transaction || fcitxDispatched_) return;
        if (status == "TARGET_NOT_FOCUSED") {
            traceFcitxFocus("ORIGINAL_IC_WAIT");
            scheduleFcitxPoll(transaction);
            return;
        }
        drainXEvents();
        if (writeTransaction_ != transaction || fcitxDispatched_) return;
        if (status != "READY") { finishFcitx(status); return; }
        if (!writeSourceAlive() || property(root_, activeAtom_) != writeHost_.window
            || Accessibility::monotonicMs() >= writeDeadline_) {
            if (Accessibility::monotonicMs() >= writeDeadline_) traceFcitxFocus("CHECK_DEADLINE");
            finishFcitx("TARGET_CHANGED");
            return;
        }
        traceFcitxFocus("COMMIT_DISPATCHED");
        fcitxDispatched_ = true;
        fcitxWriter_.commit(writeText_, [this, transaction](const QString &outcome) {
            if (writeTransaction_ == transaction) finishFcitx(outcome);
        });
    });
}
void Agent::finishFcitx(const QString &status)
{
    if (writeTransaction_.isEmpty()) return;
    Log::write(Log::Level::Debug, "writeback.focus.final", {{"code", writeFocusStage_.isEmpty() ? "NOT_WAITING" : writeFocusStage_},
        {"elapsed_ms", qMax(qint64(0), Accessibility::monotonicMs() - writeStartedAt_)}});
    Log::write(Log::Level::Info, "writeback.finished", {{"code", status}});
    send("FcitxOutcome", {{"transaction_id", writeTransaction_}, {"code", status}});
    writeTransaction_.clear();
    writeFocusStage_.clear();
    writeStartedAt_ = 0;
    writeText_.clear();
    writeOriginalText_.clear();
    fcitxDispatched_ = false;
    fcitxWriter_.cancel();
    writeSelection_.clear();
    writeSource_ = {};
    writeHost_ = {};
    writeCompatibility_ = false;
}
void Agent::cancelFcitx()
{
    if (!writeTransaction_.isEmpty()) finishFcitx(fcitxDispatched_ ? "OUTCOME_UNKNOWN" : "WRITE_CANCELLED");
    fcitxWriter_.cancel();
    writeSelection_.clear();
    writeOriginalText_.clear();
    writeSource_ = {};
    writeHost_ = {};
    writeCompatibility_ = false;
}
void Agent::send(const QString &type, const QJsonObject &payload)
{
    if (!channel_.send(envelope(type, generation_, payload))) QCoreApplication::exit(2);
}
void Agent::policy(const QJsonObject &message)
{
    released_ = readPending_ = primaryPending_ = primaryWakePending_ = false;
    cancelFcitx();
    primaryTimeout_.stop();
    if (primarySelection_) primarySelection_->cancel();
    debounce_.stop();
    candidate_.clear();
    wpsWriterPrimary_ = false;
    pressed_ = {};
    if (selectionSource_) selectionSource_->clear();
    sourceWindow_ = XCB_WINDOW_NONE;
    const auto payload = message.value("payload").toObject();
    fcitxEnabled_ = !uosCompatibilityExperiment_ && payload.value("fcitx_writeback").toBool(true);
    primaryCompatibility_ = payload.value("primary_compatibility").toBool(true);
    session_ = payload.value("session_generation").toString();
    hidden_.clear();
    for (const auto &value : payload.value("hidden_executables").toArray()) hidden_.insert(value.toString());
    enabled_ = payload.value("enabled").toBool() && !diagnosticOnly_ && lockKnown_ && !locked_ && x11_ && root_ && !xcb_connection_has_error(x11_);
    Log::write(Log::Level::Debug, "capture.policy", {{"enabled", enabled_}, {"known", lockKnown_}, {"locked", locked_}});
    accessibility_.setEnabled(enabled_);
    if (enabled_ && selectionBackend_ == "dde") registerMonitor(); else unregisterMonitor();
    send("PolicyAck", {{"session_generation", session_}, {"enabled", enabled_}, {"atspi", available_}, {"lock_known", lockKnown_}, {"locked", locked_}});
}
void Agent::requestPrimary(const QString &candidate, bool privacyVerified, bool readOnly)
{
    primaryPending_ = true;
    if (!primarySelection_ || !primarySelection_->request(pressed_.pid, pressedAt_, [this, candidate, privacyVerified, readOnly](const QString &text) {
        primaryPending_ = false;
        primaryTimeout_.stop();
        if (!enabled_ || candidate_ != candidate) return;
        if (!readSourceCurrent()
            || !primarySelection_->freshFor(pressed_.pid, pressedAt_) || Accessibility::monotonicMs() >= captureDeadline_) {
            rejectSelection("PRIMARY_UNAVAILABLE");
            return;
        }
        if (!validSelection(text)) { rejectSelection(selectionError(text)); return; }
        finishSelection({{"selection_id", QUuid::createUuid().toString(QUuid::WithoutBraces)}, {"text", text},
            {"read_only", readOnly},
            {"pid", pressed_.pid}, {"start", -1}, {"end", -1}, {"capture_method", privacyVerified ? "primary" : "primary-compat"},
            {"privacy_verified", privacyVerified}, {"privacy", classify(text) == Privacy::Normal ? "Normal" : "LocalOnly"},
            {"write_capability", "unsupported"}, {"offset_encoding", "selection-owner-opaque"}});
    })) {
        rejectSelection("PRIMARY_UNAVAILABLE");
        return;
    }
    if (!candidate_.isEmpty()) primaryTimeout_.start(int(qMin(qint64(1000), qMax(qint64(1), captureDeadline_ - Accessibility::monotonicMs()))));
}
void Agent::registerMonitor()
{
    if (!area_.isEmpty() || registering_) return;
    registering_ = true;
    auto message = QDBusMessage::createMethodCall(monitorService_, monitorPath_, monitorService_, "RegisterFullScreen");
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message, 1000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        QDBusPendingReply<QString> reply = *watcher;
        registering_ = false;
        watcher->deleteLater();
        if (reply.isError()) { Log::write(Log::Level::Error, "capture.monitor.failed", {{"code", "DDE_MONITOR_UNAVAILABLE"}}); send("Capabilities", {{"dde_mouse", false}, {"error", "DDE_MONITOR_UNAVAILABLE"}}); return; }
        static const QRegularExpression areaPattern("\\A[0-9a-f]{32}\\z");
        if (!areaPattern.match(reply.value()).hasMatch()) {
            Log::write(Log::Level::Error, "capture.monitor.failed", {{"code", "DDE_MONITOR_INVALID_AREA"}});
            send("Capabilities", {{"dde_mouse", false}, {"error", "DDE_MONITOR_INVALID_AREA"}});
            return;
        }
        area_ = reply.value();
        if (!enabled_) { unregisterMonitor(); return; }
        auto bus = QDBusConnection::sessionBus();
        bus.connect(monitorService_, monitorPath_, monitorService_, "ButtonPress", this, SLOT(buttonPress(int,int,int,QString)));
        bus.connect(monitorService_, monitorPath_, monitorService_, "ButtonRelease", this, SLOT(buttonRelease(int,int,int,QString)));
        bus.connect(monitorService_, monitorPath_, monitorService_, "KeyPress", this, SLOT(keyPress(QString,int,int,QString)));
        send("Capabilities", {{"dde_mouse", true}});
        Log::write(Log::Level::Info, "capture.monitor.ready", {{"code", monitorService_ == Service ? "DDE_MONITOR_LEGACY" : "DDE_MONITOR_NATIVE"}});
    });
}
void Agent::unregisterMonitor()
{
    if (area_.isEmpty()) return;
    auto bus = QDBusConnection::sessionBus();
    bus.disconnect(monitorService_, monitorPath_, monitorService_, "ButtonPress", this, SLOT(buttonPress(int,int,int,QString)));
    bus.disconnect(monitorService_, monitorPath_, monitorService_, "ButtonRelease", this, SLOT(buttonRelease(int,int,int,QString)));
    bus.disconnect(monitorService_, monitorPath_, monitorService_, "KeyPress", this, SLOT(keyPress(QString,int,int,QString)));
    auto message = QDBusMessage::createMethodCall(monitorService_, monitorPath_, monitorService_, "UnregisterArea");
    message << area_;
    bus.asyncCall(message, 1000);
    area_.clear();
}
Agent::Foreground Agent::foreground() const
{
    Foreground result;
    if (!x11_ || xcb_connection_has_error(x11_)) return result;
    result.window = property(root_, activeAtom_);
    if (result.window) result.pid = property(result.window, pidAtom_);
    if (result.pid <= 0 || result.pid == getpid() || result.pid == getppid()) return {};
    result.executable = QFileInfo(QString("/proc/%1/exe").arg(result.pid)).symLinkTarget();
    QFile stat(QString("/proc/%1/stat").arg(result.pid));
    if (!stat.open(QIODevice::ReadOnly)) return {};
    const auto bytes = stat.readAll();
    const auto fields = bytes.mid(bytes.lastIndexOf(')') + 2).split(' ');
    if (fields.size() > 19) result.startTime = QString::fromLatin1(fields.at(19));
    if (result.executable.isEmpty() || result.startTime.isEmpty()) return {};
    return result;
}
bool Agent::primaryFirst() const
{
    return primaryCompatibility_ && (uosCompatibilityExperiment_ || wpsWriterPrimary_);
}
bool Agent::readSourceCurrent() const
{
    const auto startedAt = Accessibility::monotonicMs();
    auto checked = [startedAt](bool success, const char *code) {
        Log::write(Log::Level::Debug, "capture.source.check", {{"success", success}, {"code", code},
            {"elapsed_ms", double(Accessibility::monotonicMs() - startedAt)}});
        return success;
    };
    if (!selectionSource_ || !selectionSource_->valid()) return checked(false, "SOURCE_BINDING_INVALID");
    if (hidden_.contains(selectionSource_->host().executable) || hidden_.contains(pressed_.executable))
        return checked(false, "SOURCE_HIDDEN");
    if (selectionSource_->embedded() && !selectionSource_->containsPoint(horizontal_, vertical_))
        return checked(false, "SOURCE_POINT_CHANGED");
    if (primaryFirst()) return checked(true, wpsWriterPrimary_ ? "WPS_WRITER_BOUND_SOURCE_CURRENT" : "UOS_BOUND_SOURCE_CURRENT");
    const auto current = foreground();
    const auto &host = selectionSource_->host();
    const bool matches = current.pid == host.pid && current.window == host.window && current.startTime == host.startTime;
    return checked(matches, matches ? "SOURCE_CURRENT" : "SOURCE_HOST_CHANGED");
}
quint32 Agent::property(quint32 window, quint32 atom) const
{
    if (!x11_ || !window || !atom) return 0;
    auto *reply = xcb_get_property_reply(x11_, xcb_get_property(x11_, false, window, atom, XCB_GET_PROPERTY_TYPE_ANY, 0, 1), nullptr);
    quint32 value = 0;
    if (reply && reply->format == 32 && xcb_get_property_value_length(reply) == 4)
        memcpy(&value, xcb_get_property_value(reply), 4);
    free(reply);
    return value;
}
bool Agent::pointerIsOurs() const
{
    if (!x11_) return false;
    auto window = root_;
    for (int depth = 0; window && depth < 32; ++depth) {
        if (windowIsOurs(window)) return true;
        auto *reply = xcb_query_pointer_reply(x11_, xcb_query_pointer(x11_, window), nullptr);
        window = reply ? reply->child : quint32(XCB_WINDOW_NONE);
        free(reply);
    }
    return false;
}
bool Agent::windowIsOurs(quint32 window) const
{
    if (!window || window == root_) return false;
    const auto pid = property(window, pidAtom_);
    if (pid == quint32(getpid()) || pid == quint32(getppid()) || internalWindows_.contains(window)) return true;
    for (const auto internal : internalWindows_) {
        auto ancestor = internal;
        for (int depth = 0; ancestor && ancestor != root_ && depth < 16; ++depth) {
            if (ancestor == window) return true;
            auto *reply = xcb_query_tree_reply(x11_, xcb_query_tree(x11_, ancestor), nullptr);
            ancestor = reply ? reply->parent : quint32(XCB_WINDOW_NONE);
            free(reply);
        }
    }
    return false;
}
void Agent::invalidate(const QString &reason)
{
    released_ = readPending_ = primaryPending_ = primaryWakePending_ = false;
    if (!candidate_.isEmpty() || sourceWindow_)
        Log::write(Log::Level::Debug, "capture.invalidated", {{"code", reason.toUpper()}});
    cancelFcitx();
    accessibility_.cancelCapture();
    primaryTimeout_.stop();
    if (primarySelection_) primarySelection_->cancel();
    debounce_.stop();
    candidate_.clear();
    wpsWriterPrimary_ = false;
    pressed_ = {};
    if (selectionSource_) selectionSource_->clear();
    sourceWindow_ = XCB_WINDOW_NONE;
    send(reason, {{"session_generation", session_}});
}
void Agent::initializeDesktopGuards()
{
    int screenIndex = 0;
    x11_ = xcb_connect(nullptr, &screenIndex);
    if (xcb_connection_has_error(x11_)) {
        Log::write(Log::Level::Error, "capture.x11.failed", {{"code", "X11_UNAVAILABLE"}});
        xcb_disconnect(x11_);
        x11_ = nullptr;
        send("Capabilities", {{"error", "X11_UNAVAILABLE"}});
    } else {
        auto screens = xcb_setup_roots_iterator(xcb_get_setup(x11_));
        for (int index = 0; index < screenIndex && screens.rem; ++index) xcb_screen_next(&screens);
        if (screens.rem) root_ = screens.data->root;
        auto atom = [this](const QByteArray &name) {
            auto *reply = xcb_intern_atom_reply(x11_, xcb_intern_atom(x11_, false, name.size(), name.constData()), nullptr);
            const quint32 value = reply ? reply->atom : quint32(XCB_ATOM_NONE);
            free(reply);
            return value;
        };
        activeAtom_ = atom("_NET_ACTIVE_WINDOW");
        pidAtom_ = atom("_NET_WM_PID");
        const uint32_t mask = XCB_EVENT_MASK_PROPERTY_CHANGE;
        xcb_change_window_attributes(x11_, root_, XCB_CW_EVENT_MASK, &mask);
        xcb_flush(x11_);
        auto *notifier = new QSocketNotifier(xcb_get_file_descriptor(x11_), QSocketNotifier::Read, this);
        connect(notifier, &QSocketNotifier::activated, this, [this, notifier] {
            drainXEvents();
            if (xcb_connection_has_error(x11_)) {
                notifier->setEnabled(false);
                lockKnown_ = false;
                lockedChanged(true);
                send("Capabilities", {{"error", "X11_DISCONNECTED"}});
            }
        });
        auto *events = new QTimer(this);
        events->setInterval(100);
        connect(events, &QTimer::timeout, this, [this, events, notifier] {
            if (xcb_connection_has_error(x11_)) {
                events->stop();
                notifier->setEnabled(false);
                lockedChanged(true);
                lockKnown_ = false;
                send("Capabilities", {{"error", "X11_DISCONNECTED"}});
                return;
            }
            drainXEvents();
        });
        events->start();
    }
    auto bus = QDBusConnection::sessionBus();
    const QString nativeMonitor = "org.deepin.dde.XEventMonitor1";
    const bool nativeAvailable = bus.interface() && (bus.interface()->isServiceRegistered(nativeMonitor).value()
        || bus.interface()->activatableServiceNames().value().contains(nativeMonitor));
    monitorService_ = nativeAvailable ? nativeMonitor : Service;
    monitorPath_ = nativeAvailable ? "/org/deepin/dde/XEventMonitor1" : Path;
    const QString service = "com.deepin.SessionManager";
    const QString path = "/com/deepin/SessionManager";
    const bool subscribed = bus.connect(service, path, service, "LockedChanged", this, SLOT(lockedChanged(bool)));
    auto *owner = new QDBusServiceWatcher(service, bus, QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(owner, &QDBusServiceWatcher::serviceOwnerChanged, this, [this] {
        lockedChanged(true);
        lockKnown_ = false;
        send("LockState", {{"known", false}, {"locked", true}});
        queryLockState();
    });
    if (!subscribed) { send("LockState", {{"known", false}, {"locked", true}}); return; }
    auto *retry = new QTimer(this);
    retry->setInterval(2000);
    connect(retry, &QTimer::timeout, this, [this] { if (!lockKnown_) queryLockState(); });
    retry->start();
    queryLockState();
}
void Agent::queryLockState()
{
    if (lockQuery_) return;
    lockQuery_ = true;
    const auto epoch = lockEpoch_;
    const QString service = "com.deepin.SessionManager";
    const QString path = "/com/deepin/SessionManager";
    auto bus = QDBusConnection::sessionBus();
    auto message = QDBusMessage::createMethodCall(service, path, "org.freedesktop.DBus.Properties", "Get");
    message << service << "Locked";
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(message, 1000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, epoch] {
        QDBusPendingReply<QDBusVariant> reply = *watcher;
        watcher->deleteLater();
        lockQuery_ = false;
        if (lockEpoch_ != epoch) return;
        if (reply.isError() || reply.value().variant().metaType().id() != QMetaType::Bool) {
            Log::write(Log::Level::Debug, "session.lock.unavailable", {{"code", "LOCK_STATE_UNKNOWN"}});
            send("LockState", {{"known", false}, {"locked", true}});
            return;
        }
        lockedChanged(reply.value().variant().toBool());
    });
}
void Agent::lockedChanged(bool locked)
{
    Log::write(Log::Level::Info, "session.lock.changed", {{"locked", locked}});
    ++lockEpoch_;
    lockKnown_ = true;
    locked_ = locked;
    if (locked) {
        enabled_ = false;
        accessibility_.setEnabled(false);
        unregisterMonitor();
        invalidate("SessionLocked");
    }
    send("LockState", {{"known", lockKnown_}, {"locked", locked_}});
}
void Agent::drainXEvents()
{
    while (auto *event = xcb_poll_for_event(x11_)) {
        if (primarySelection_ && primarySelection_->handle(event)) { free(event); continue; }
        const auto type = event->response_type & 0x7f;
        const auto watched = sourceWindow_ ? sourceWindow_ : selectionSource_ ? selectionSource_->host().window : pressed_.window;
        if (type == XCB_DESTROY_NOTIFY && watched && (reinterpret_cast<xcb_destroy_notify_event_t *>(event)->window == watched
            || (selectionSource_ && selectionSource_->watches(reinterpret_cast<xcb_destroy_notify_event_t *>(event)->window)))) {
            Log::write(Log::Level::Debug, "capture.source.changed", {{"code", "SOURCE_DESTROYED"}});
            invalidate("TargetInvalidated");
        }
        if (type == XCB_REPARENT_NOTIFY && watched && selectionSource_
            && selectionSource_->watches(reinterpret_cast<xcb_reparent_notify_event_t *>(event)->window)) {
            Log::write(Log::Level::Debug, "capture.source.changed", {{"code", "SOURCE_REPARENTED"}});
            invalidate("TargetInvalidated");
        }
        if (type == XCB_UNMAP_NOTIFY && watched && selectionSource_
            && selectionSource_->watches(reinterpret_cast<xcb_unmap_notify_event_t *>(event)->window)) {
            Log::write(Log::Level::Debug, "capture.source.changed", {{"code", "SOURCE_UNMAPPED"}});
            invalidate("TargetInvalidated");
        }
        if (type == XCB_PROPERTY_NOTIFY && watched) {
            const auto *change = reinterpret_cast<xcb_property_notify_event_t *>(event);
            if (selectionSource_ && selectionSource_->watches(change->window) && !selectionSource_->valid()) {
                Log::write(Log::Level::Debug, "capture.source.changed", {{"code", "SOURCE_IDENTITY_CHANGED"}});
                invalidate("TargetInvalidated");
            }
            if (change->window == root_ && change->atom == activeAtom_) {
                const auto active = property(root_, activeAtom_);
                if (active != watched && !windowIsOurs(active)) {
                    if (primaryFirst()) {
                        Log::write(Log::Level::Debug, "writeback.active.deferred", {{"code", "ACTIVE_HOST_CHANGED"}});
                        free(event);
                        continue;
                    }
                    Log::write(Log::Level::Debug, "capture.source.changed", {{"code", "ACTIVE_HOST_CHANGED"},
                        {"x11_timestamp", double(change->time)}});
                    invalidate("TargetInvalidated");
                }
            }
        }
        free(event);
    }
}
void Agent::buttonPress(int button, int horizontal, int vertical, const QString &area)
{
    beginSelection(button, horizontal, vertical, area, true);
}
void Agent::keyPress(const QString &key, int, int, const QString &area)
{
    if (enabled_ && selectionBackend_ == "dde" && area == area_
        && (key == "Escape" || key == "Esc" || key == QString(QChar(0x1b)))) invalidate("OverlayDismissed");
}
void Agent::x11ButtonPress(int button, int horizontal, int vertical, quint32 timestamp, qint64 observedAt)
{
    if (enabled_ && button == 1)
        Log::write(Log::Level::Debug, "capture.x11.press", {{"x11_timestamp", double(timestamp)}, {"observed_ms", double(observedAt)}});
    beginSelection(button, horizontal, vertical, {}, false, timestamp, observedAt);
}
void Agent::beginSelection(int button, int horizontal, int vertical, const QString &area, bool fromDde, quint32 timestamp, qint64 observedAt)
{
    if (!enabled_ || (fromDde && (selectionBackend_ != "dde" || area != area_)) || (!fromDde && selectionBackend_ != "x11")) return;
    if (button == 1 && timestamp && primarySelection_) primarySelection_->arm(timestamp);
    internalPress_ = pointerIsOurs();
    if (internalPress_) return;
    if (x11_) {
        free(xcb_get_input_focus_reply(x11_, xcb_get_input_focus(x11_), nullptr));
        drainXEvents();
    }
    invalidate("OutsideClick");
    if (button != 1) return;
    debounce_.stop();
    candidate_ = QUuid::createUuid().toString(QUuid::WithoutBraces);
    pressed_ = foreground();
    if (!selectionSource_ || !selectionSource_->bind(pressed_.window, horizontal, vertical)) {
        Log::write(Log::Level::Debug, "capture.candidate.ignored", {{"code", "SOURCE_BINDING_UNAVAILABLE"}});
        candidate_.clear();
        pressed_ = {};
        return;
    }
    pressed_ = selectionSource_->document();
    if (pressed_.pid == getpid() || pressed_.pid == getppid()) {
        candidate_.clear(); pressed_ = {}; selectionSource_->clear(); return;
    }
    if (selectionSource_->embedded())
        Log::write(Log::Level::Debug, "capture.source.bound", {{"code", "EMBEDDED_DOCUMENT"}});
    pressedAt_ = observedAt ? observedAt : Accessibility::monotonicMs();
    if (!timestamp && primarySelection_) primarySelection_->arm();
    if (hidden_.contains(pressed_.executable) || hidden_.contains(selectionSource_->host().executable)) {
        Log::write(Log::Level::Debug, "capture.candidate.ignored", {{"code", "SOURCE_HIDDEN"}}); pressed_ = {};
    }
    if (pressed_.pid <= 0) {
        Log::write(Log::Level::Debug, "capture.candidate.ignored", {{"code", "SOURCE_UNAVAILABLE"}});
        candidate_.clear();
        selectionSource_->clear();
        return;
    }
    wpsWriterPrimary_ = !uosCompatibilityExperiment_ && primaryCompatibility_ && selectionSource_->wpsWriter();
    if (!primaryFirst()) accessibility_.beginCapture(pressed_.pid, pressedAt_, candidate_, horizontal, vertical);
    if (wpsWriterPrimary_) Log::write(Log::Level::Debug, "capture.route", {{"code", "WPS_WRITER_PRIMARY"}});
    Log::write(Log::Level::Debug, "capture.gesture.press", {{"code", fromDde ? "DDE" : "XRECORD"}});
    send("Candidate", {{"session_generation", session_}, {"candidate_id", candidate_},
        {"capture_route", wpsWriterPrimary_ ? "wps-writer-primary" : ""}});
}
void Agent::buttonRelease(int button, int horizontal, int vertical, const QString &area)
{
    endSelection(button, horizontal, vertical, area, true);
}
void Agent::x11ButtonRelease(int button, int horizontal, int vertical, quint32 timestamp, qint64 observedAt)
{
    if (enabled_ && button == 1)
        Log::write(Log::Level::Debug, "capture.x11.release", {{"x11_timestamp", double(timestamp)}, {"observed_ms", double(observedAt)}});
    endSelection(button, horizontal, vertical, {}, false, observedAt);
}
void Agent::endSelection(int button, int horizontal, int vertical, const QString &area, bool fromDde, qint64 observedAt)
{
    if (internalPress_) { internalPress_ = false; return; }
    if (!enabled_ || (fromDde && (selectionBackend_ != "dde" || area != area_)) || (!fromDde && selectionBackend_ != "x11") || button != 1 || pressed_.pid <= 0) return;
    horizontal_ = horizontal;
    vertical_ = vertical;
    if (selectionSource_ && selectionSource_->embedded()
        && (!readSourceCurrent() || !selectionSource_->containsPoint(horizontal, vertical))) {
        invalidate("TargetInvalidated");
        return;
    }
    Log::write(Log::Level::Debug, "capture.gesture.release", {{"code", fromDde ? "DDE" : "XRECORD"}});
    captureDeadline_ = (observedAt ? observedAt : Accessibility::monotonicMs()) + 1200;
    released_ = true;
    debounce_.start(primaryFirst() ? 0 : 60);
}
}
