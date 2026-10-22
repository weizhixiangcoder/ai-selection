#include <atspi/atspi.h>
#include "accessibility.h"
#include "domain/contracts.h"
#include <QFile>
#include <QUuid>
#include <chrono>
#include <functional>
#include <unistd.h>

namespace Selection {
struct Accessibility::Backend {
    Accessibility *owner = nullptr;
    GMainContext *context = nullptr;
    GMainLoop *loop = nullptr;
    AtspiEventListener *listener = nullptr;
    AtspiAccessible *source = nullptr;
    qint64 selectedAt = 0;
    bool enabled = false;
    void resetSource()
    {
        if (source) g_object_unref(source);
        source = nullptr;
    }
    static void selectionChanged(AtspiEvent *event, void *data)
    {
        auto *backend = static_cast<Backend *>(data);
        if (backend->enabled) {
            backend->resetSource();
            backend->source = event->source ? ATSPI_ACCESSIBLE(g_object_ref(event->source)) : nullptr;
            backend->selectedAt = Accessibility::monotonicMs();
        }
        g_boxed_free(ATSPI_TYPE_EVENT, event);
    }
    QJsonObject read(AtspiAccessible *target, qint64 expectedPid)
    {
        auto reject = [](const QString &code) { return QJsonObject{{"error", code}}; };
        if (!target) return reject("SELECT_UNAVAILABLE");
        GError *error = nullptr;
        const qint64 pid = atspi_accessible_get_process_id(target, &error);
        if (error) { g_error_free(error); return reject("IDENTITY_UNAVAILABLE"); }
        if (pid != expectedPid || pid == getpid() || pid == getppid()) return reject("IDENTITY_MISMATCH");
        AtspiAccessible *ancestor = ATSPI_ACCESSIBLE(g_object_ref(target));
        bool safe = false;
        for (int depth = 0; ancestor && depth < 16; ++depth) {
            const auto role = atspi_accessible_get_role(ancestor, &error);
            if (error || role == ATSPI_ROLE_PASSWORD_TEXT || role == ATSPI_ROLE_UNKNOWN || role == ATSPI_ROLE_INVALID) {
                if (error) { g_error_free(error); error = nullptr; }
                g_object_unref(ancestor);
                return reject("POLICY_BLOCKED");
            }
            auto *states = atspi_accessible_get_state_set(ancestor);
            if (!states || atspi_state_set_contains(states, ATSPI_STATE_DEFUNCT)) {
                if (states) g_object_unref(states);
                g_object_unref(ancestor);
                return reject("TARGET_INVALIDATED");
            }
            g_object_unref(states);
            if (role == ATSPI_ROLE_APPLICATION) { safe = true; g_object_unref(ancestor); break; }
            auto *parent = atspi_accessible_get_parent(ancestor, &error);
            g_object_unref(ancestor);
            ancestor = parent;
            if (error) { g_error_free(error); if (ancestor) g_object_unref(ancestor); return reject("POLICY_BLOCKED"); }
        }
        if (!safe) { if (ancestor) g_object_unref(ancestor); return reject("POLICY_BLOCKED"); }
        auto *text = atspi_accessible_get_text_iface(target);
        if (!text) return reject("SELECT_UNAVAILABLE");
        const int count = atspi_text_get_n_selections(text, &error);
        if (error || count != 1) {
            if (error) g_error_free(error);
            g_object_unref(text);
            return reject("SELECTION_RANGE_UNSUPPORTED");
        }
        auto *range = atspi_text_get_selection(text, 0, &error);
        if (error || !range || range->start_offset < 0 || range->end_offset <= range->start_offset
            || range->end_offset - range->start_offset > 40000) {
            if (error) g_error_free(error);
            if (range) g_boxed_free(ATSPI_TYPE_RANGE, range);
            g_object_unref(text);
            return reject("SELECTION_RANGE_UNSUPPORTED");
        }
        const int start = range->start_offset;
        const int end = range->end_offset;
        g_boxed_free(ATSPI_TYPE_RANGE, range);
        gchar *bytes = atspi_text_get_text(text, start, end, &error);
        QString selected;
        if (!error && bytes && g_utf8_validate(bytes, -1, nullptr)) selected = QString::fromUtf8(bytes);
        g_free(bytes);
        if (error || !validSelection(selected)) {
            if (error) g_error_free(error);
            g_object_unref(text);
            return reject("SELECTION_INVALID");
        }
        auto *check = atspi_text_get_selection(text, 0, &error);
        const bool unchanged = !error && check && check->start_offset == start && check->end_offset == end;
        if (check) g_boxed_free(ATSPI_TYPE_RANGE, check);
        if (error) { g_error_free(error); error = nullptr; }
        g_object_unref(text);
        if (!unchanged) return reject("TARGET_INVALIDATED");
        return {{"selection_id", QUuid::createUuid().toString(QUuid::WithoutBraces)}, {"text", selected},
            {"pid", qint64(pid)}, {"start", start}, {"end", end}, {"capture_method", "atspi"},
            {"privacy", classify(selected) == Privacy::Normal ? "Normal" : "LocalOnly"},
            {"write_capability", "unsupported"}, {"offset_encoding", "atspi-native-unverified"}};
    }
#ifdef SELECTION_TEST_PROBE
    AtspiAccessible *find(AtspiAccessible *node, const QString &control, int &budget, qint64 deadline)
    {
        if (!node || --budget < 0 || Accessibility::monotonicMs() > deadline) return nullptr;
        GError *error = nullptr;
        gchar *name = atspi_accessible_get_name(node, &error);
        const bool matches = !error && name && QString::fromUtf8(name) == control;
        g_free(name);
        if (error) { g_error_free(error); return nullptr; }
        if (matches) return ATSPI_ACCESSIBLE(g_object_ref(node));
        const int children = atspi_accessible_get_child_count(node, &error);
        if (error) { g_error_free(error); return nullptr; }
        for (int index = 0; index < children && budget > 0; ++index) {
            auto *child = atspi_accessible_get_child_at_index(node, index, &error);
            if (error) { g_error_free(error); error = nullptr; continue; }
            auto *found = find(child, control, budget, deadline);
            if (child) g_object_unref(child);
            if (found) return found;
        }
        return nullptr;
    }
#endif
};
static void enqueue(GMainContext *context, std::function<void()> callback)
{
    auto *task = new std::function<void()>(std::move(callback));
    g_main_context_invoke_full(context, G_PRIORITY_DEFAULT, [](void *data) -> gboolean {
        (*static_cast<std::function<void()> *>(data))();
        return G_SOURCE_REMOVE;
    }, task, [](void *data) { delete static_cast<std::function<void()> *>(data); });
}
Accessibility::Accessibility(QObject *parent) : QThread(parent) { }
Accessibility::~Accessibility()
{
    requestInterruption();
    if (ready_) enqueue(backend_->context, [this] { g_main_loop_quit(backend_->loop); });
    wait();
}
qint64 Accessibility::monotonicMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
void Accessibility::run()
{
    Backend backend;
    backend.owner = this;
    backend_ = &backend;
    backend.context = g_main_context_new();
    g_main_context_push_thread_default(backend.context);
    atspi_set_main_context(backend.context);
    const bool available = atspi_init() == 0;
    atspi_set_timeout(80, 80);
    backend.loop = g_main_loop_new(backend.context, false);
    backend.listener = atspi_event_listener_new(&Backend::selectionChanged, &backend, nullptr);
    GError *error = nullptr;
    const bool listening = available && atspi_event_listener_register(backend.listener, "object:text-selection-changed", &error);
    if (error) g_error_free(error);
    ready_ = true;
    emit initialized(listening);
    if (!isInterruptionRequested()) g_main_loop_run(backend.loop);
    ready_ = false;
    atspi_event_listener_deregister(backend.listener, "object:text-selection-changed", nullptr);
    backend.resetSource();
    g_object_unref(backend.listener);
    atspi_exit();
    g_main_loop_unref(backend.loop);
    g_main_context_pop_thread_default(backend.context);
    g_main_context_unref(backend.context);
    backend_ = nullptr;
}
void Accessibility::setEnabled(bool enabled)
{
    if (!ready_) return;
    enqueue(backend_->context, [this, enabled] {
        backend_->enabled = enabled;
        backend_->resetSource();
    });
}
void Accessibility::capture(qint64 pid, qint64 since, const QString &candidate)
{
    if (!ready_) { emit captured(candidate, {{"error", "A11Y_UNAVAILABLE"}}); return; }
    enqueue(backend_->context, [this, pid, since, candidate] {
        auto *backend = backend_;
        const auto result = backend->enabled && backend->selectedAt > since && monotonicMs() - backend->selectedAt <= 1500
            ? backend->read(backend->source, pid) : QJsonObject{{"error", "SELECTION_NOT_FRESH"}};
        emit captured(candidate, result);
    });
}
#ifdef SELECTION_TEST_PROBE
void Accessibility::probe(qint64 pid, const QString &control)
{
    if (!ready_) { emit captured("probe", {{"error", "A11Y_UNAVAILABLE"}}); return; }
    enqueue(backend_->context, [this, pid, control] {
        auto *desktop = atspi_get_desktop(0);
        GError *error = nullptr;
        AtspiAccessible *target = nullptr;
        const int count = desktop ? atspi_accessible_get_child_count(desktop, &error) : 0;
        if (error) { g_error_free(error); error = nullptr; }
        for (int index = 0; index < count && !target; ++index) {
            auto *application = atspi_accessible_get_child_at_index(desktop, index, &error);
            if (error) { g_error_free(error); error = nullptr; continue; }
            if (application && atspi_accessible_get_process_id(application, &error) == pid && !error) {
                int budget = 256;
                target = backend_->find(application, control, budget, monotonicMs() + 2000);
            }
            if (error) { g_error_free(error); error = nullptr; }
            if (application) g_object_unref(application);
        }
        const auto result = backend_->read(target, pid);
        if (target) g_object_unref(target);
        if (desktop) g_object_unref(desktop);
        emit captured("probe", result);
    });
}
#endif
}
