#include "agent.h"
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QDBusVariant>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <cstring>
#include <QUuid>
#include <QSocketNotifier>
#include <xcb/xcb.h>
#include <unistd.h>

namespace Selection {
static const QString Service = "com.deepin.api.XEventMonitor";
static const QString Path = "/com/deepin/api/XEventMonitor";
Agent::Agent(qintptr descriptor, bool diagnosticOnly, QObject *parent)
    : QObject(parent), channel_(descriptor), generation_(QUuid::createUuid().toString(QUuid::WithoutBraces)), diagnosticOnly_(diagnosticOnly)
{
    connect(&channel_, &Channel::failed, this, [] { QCoreApplication::exit(2); });
    connect(&channel_, &Channel::messageReceived, this, [this](const QJsonObject &message) {
        const auto type = message.value("type").toString();
        if (type == "Hello") { send("Hello", {{"protocol", 1}, {"capture", "atspi"}, {"write", false}}); return; }
        if (message.value("agent_generation").toString() != generation_) return;
        if (type == "PolicyUpdate") policy(message);
        else if (type == "CancelRead") {
            const auto payload = message.value("payload").toObject();
            if (payload.value("candidate_id").toString() == candidate_ && payload.value("session_generation").toString() == session_) {
                debounce_.stop();
                candidate_.clear();
                pressed_ = {};
            }
        }
        else if (type == "Shutdown") QCoreApplication::quit();
        else if (type == "PrepareWrite" || type == "CommitWrite") send("WriteOutcome", {{"status", "RejectedNoChange"}, {"error", "ADAPTER_NOT_CERTIFIED"}});
    });
    debounce_.setSingleShot(true);
    debounce_.setInterval(60);
    connect(&debounce_, &QTimer::timeout, this, [this] {
        const auto current = foreground();
        if (!enabled_ || candidate_.isEmpty() || pressed_.pid != current.pid || pressed_.window != current.window || pressed_.startTime != current.startTime) return;
        accessibility_.capture(current.pid, pressedAt_, candidate_);
    });
    connect(&accessibility_, &Accessibility::initialized, this, [this](bool available) {
        available_ = available;
        accessibility_.setEnabled(enabled_);
        send("Capabilities", {{"atspi", available}, {"write", false}});
    });
    connect(&accessibility_, &Accessibility::captured, this, [this](const QString &candidate, QJsonObject result) {
        if (!enabled_ || candidate_.isEmpty() || candidate != candidate_) return;
        const auto current = foreground();
        if (pressed_.pid != current.pid || pressed_.window != current.window || pressed_.startTime != current.startTime) return;
        if (result.contains("error")) {
            send("SelectionRejected", {{"error", result.value("error")}, {"candidate_id", candidate_}, {"session_generation", session_}});
            candidate_.clear();
            pressed_ = {};
            return;
        }
        result.insert("x", horizontal_);
        result.insert("y", vertical_);
        result.insert("executable", pressed_.executable);
        result.insert("pid_start_time", pressed_.startTime);
        result.insert("source_window", double(pressed_.window));
        result.insert("session_generation", session_);
        result.insert("candidate_id", candidate_);
        sourceWindow_ = pressed_.window;
        const uint32_t mask = XCB_EVENT_MASK_STRUCTURE_NOTIFY;
        xcb_change_window_attributes(x11_, sourceWindow_, XCB_CW_EVENT_MASK, &mask);
        xcb_flush(x11_);
        send("SelectionReady", result);
    });
    if (!diagnosticOnly_) {
        initializeDesktopGuards();
        accessibility_.start();
    }
}
Agent::~Agent()
{
    unregisterMonitor();
    if (x11_) xcb_disconnect(x11_);
}
void Agent::send(const QString &type, const QJsonObject &payload)
{
    if (!channel_.send(envelope(type, generation_, payload))) QCoreApplication::exit(2);
}
void Agent::policy(const QJsonObject &message)
{
    debounce_.stop();
    candidate_.clear();
    pressed_ = {};
    sourceWindow_ = XCB_WINDOW_NONE;
    const auto payload = message.value("payload").toObject();
    session_ = payload.value("session_generation").toString();
    hidden_.clear();
    for (const auto &value : payload.value("hidden_executables").toArray()) hidden_.insert(value.toString());
    enabled_ = payload.value("enabled").toBool() && !diagnosticOnly_ && lockKnown_ && !locked_ && x11_ && root_ && !xcb_connection_has_error(x11_);
    accessibility_.setEnabled(enabled_);
    if (enabled_) registerMonitor(); else unregisterMonitor();
    send("PolicyAck", {{"session_generation", session_}, {"enabled", enabled_}, {"atspi", available_}, {"lock_known", lockKnown_}, {"locked", locked_}});
}
void Agent::registerMonitor()
{
    if (!area_.isEmpty() || registering_) return;
    registering_ = true;
    auto message = QDBusMessage::createMethodCall(Service, Path, Service, "RegisterFullScreen");
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message, 1000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        QDBusPendingReply<QString> reply = *watcher;
        registering_ = false;
        watcher->deleteLater();
        if (reply.isError()) { send("Capabilities", {{"dde_mouse", false}, {"error", "DDE_MONITOR_UNAVAILABLE"}}); return; }
        area_ = reply.value();
        if (!enabled_) { unregisterMonitor(); return; }
        auto bus = QDBusConnection::sessionBus();
        bus.connect(Service, Path, Service, "ButtonPress", this, SLOT(buttonPress(int,int,int,QString)));
        bus.connect(Service, Path, Service, "ButtonRelease", this, SLOT(buttonRelease(int,int,int,QString)));
        send("Capabilities", {{"dde_mouse", true}});
    });
}
void Agent::unregisterMonitor()
{
    if (area_.isEmpty()) return;
    auto bus = QDBusConnection::sessionBus();
    bus.disconnect(Service, Path, Service, "ButtonPress", this, SLOT(buttonPress(int,int,int,QString)));
    bus.disconnect(Service, Path, Service, "ButtonRelease", this, SLOT(buttonRelease(int,int,int,QString)));
    auto message = QDBusMessage::createMethodCall(Service, Path, Service, "UnregisterArea");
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
        const auto pid = property(window, pidAtom_);
        if (pid == quint32(getpid()) || pid == quint32(getppid())) return true;
        auto *reply = xcb_query_pointer_reply(x11_, xcb_query_pointer(x11_, window), nullptr);
        window = reply ? reply->child : quint32(XCB_WINDOW_NONE);
        free(reply);
    }
    return false;
}
void Agent::invalidate(const QString &reason)
{
    debounce_.stop();
    candidate_.clear();
    pressed_ = {};
    if (x11_ && sourceWindow_) {
        const uint32_t mask = 0;
        xcb_change_window_attributes(x11_, sourceWindow_, XCB_CW_EVENT_MASK, &mask);
        xcb_flush(x11_);
    }
    sourceWindow_ = XCB_WINDOW_NONE;
    send(reason, {{"session_generation", session_}});
}
void Agent::initializeDesktopGuards()
{
    int screenIndex = 0;
    x11_ = xcb_connect(nullptr, &screenIndex);
    if (xcb_connection_has_error(x11_)) {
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
    const QString service = "com.deepin.SessionManager";
    const QString path = "/com/deepin/SessionManager";
    const bool subscribed = bus.connect(service, path, service, "LockedChanged", this, SLOT(lockedChanged(bool)));
    auto *owner = new QDBusServiceWatcher(service, bus, QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(owner, &QDBusServiceWatcher::serviceOwnerChanged, this, [this] {
        lockSignalReceived_ = true;
        lockedChanged(true);
        lockKnown_ = false;
        send("LockState", {{"known", false}, {"locked", true}});
    });
    if (!subscribed) { send("LockState", {{"known", false}, {"locked", true}}); return; }
    auto message = QDBusMessage::createMethodCall(service, path, "org.freedesktop.DBus.Properties", "Get");
    message << service << "Locked";
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(message, 1000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        QDBusPendingReply<QDBusVariant> reply = *watcher;
        watcher->deleteLater();
        if (lockSignalReceived_) return;
        if (reply.isError() || reply.value().variant().metaType().id() != QMetaType::Bool) {
            send("LockState", {{"known", false}, {"locked", true}});
            return;
        }
        lockedChanged(reply.value().variant().toBool());
    });
}
void Agent::lockedChanged(bool locked)
{
    lockSignalReceived_ = true;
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
        const auto type = event->response_type & 0x7f;
        const auto watched = sourceWindow_ ? sourceWindow_ : pressed_.window;
        if (type == XCB_DESTROY_NOTIFY && watched && reinterpret_cast<xcb_destroy_notify_event_t *>(event)->window == watched)
            invalidate("TargetInvalidated");
        if (type == XCB_PROPERTY_NOTIFY && watched) {
            const auto *change = reinterpret_cast<xcb_property_notify_event_t *>(event);
            if (change->window == root_ && change->atom == activeAtom_) {
                const auto active = property(root_, activeAtom_);
                const auto pid = property(active, pidAtom_);
                if (active != watched && pid != quint32(getppid()) && pid != quint32(getpid())) invalidate("TargetInvalidated");
            }
        }
        free(event);
    }
}
void Agent::buttonPress(int button, int horizontal, int vertical, const QString &area)
{
    Q_UNUSED(horizontal); Q_UNUSED(vertical);
    if (!enabled_ || area != area_) return;
    if (pointerIsOurs()) return;
    invalidate("OutsideClick");
    if (button != 1) return;
    debounce_.stop();
    candidate_ = QUuid::createUuid().toString(QUuid::WithoutBraces);
    pressed_ = foreground();
    pressedAt_ = Accessibility::monotonicMs();
    if (hidden_.contains(pressed_.executable)) pressed_ = {};
    if (pressed_.pid <= 0) return;
    send("Candidate", {{"session_generation", session_}, {"candidate_id", candidate_}});
}
void Agent::buttonRelease(int button, int horizontal, int vertical, const QString &area)
{
    if (!enabled_ || area != area_ || button != 1 || pressed_.pid <= 0) return;
    horizontal_ = horizontal;
    vertical_ = vertical;
    debounce_.start();
}
}
