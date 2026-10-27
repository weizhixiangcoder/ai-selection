#include <atspi/atspi.h>
#include "accessibility.h"
#include "domain/contracts.h"
#include "domain/processidentity.h"
#include "diagnostics/logging.h"
#include <QFile>
#include <QFileInfo>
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
    enum class ReadMode { Event, Primary, Baseline, Changed };
    AtspiAccessible *baselineTarget = nullptr;
    QString baselineCandidate;
    qint64 baselineSince = 0;
    int baselineStart = -1;
    int baselineEnd = -1;
    void resetBaseline()
    {
        if (baselineTarget) g_object_unref(baselineTarget);
        baselineTarget = nullptr;
        baselineCandidate.clear();
        baselineSince = 0;
        baselineStart = -1;
        baselineEnd = -1;
    }
    QJsonObject saveBaseline(AtspiAccessible *target, int start, int end)
    {
        if (baselineTarget) g_object_unref(baselineTarget);
        baselineTarget = ATSPI_ACCESSIBLE(g_object_ref(target));
        baselineStart = start;
        baselineEnd = end;
        return {{"baseline", true}};
    }
    void resetSource()
    {
        if (source) g_object_unref(source);
        source = nullptr;
    }
    static void selectionChanged(AtspiEvent *event, void *data)
    {
        auto *backend = static_cast<Backend *>(data);
        if (backend->enabled) {
            Log::write(Log::Level::Debug, "capture.atspi.selection");
            backend->resetSource();
            backend->source = event->source ? ATSPI_ACCESSIBLE(g_object_ref(event->source)) : nullptr;
            backend->selectedAt = Accessibility::monotonicMs();
        }
        g_boxed_free(ATSPI_TYPE_EVENT, event);
    }
    QJsonObject read(AtspiAccessible *target, qint64 expectedPid, ReadMode mode = ReadMode::Event, bool primaryOnly = false)
    {
        const bool allowPrimary = mode == ReadMode::Primary;
        auto reject = [](const QString &code) { return QJsonObject{{"error", code}}; };
        if (!target) return reject("SELECT_UNAVAILABLE");
        GError *error = nullptr;
        const qint64 pid = atspi_accessible_get_process_id(target, &error);
        if (error) { g_error_free(error); return reject("IDENTITY_UNAVAILABLE"); }
        if (!relatedProcess(pid, expectedPid) || pid == getpid() || pid == getppid()) return reject("IDENTITY_MISMATCH");
        AtspiAccessible *ancestor = ATSPI_ACCESSIBLE(g_object_ref(target));
        bool safe = false;
        bool readOnly = true;
        const auto deadline = Accessibility::monotonicMs() + 800;
        for (int depth = 0; ancestor && depth < 64 && Accessibility::monotonicMs() < deadline; ++depth) {
            const auto role = atspi_accessible_get_role(ancestor, &error);
            if (error || role == ATSPI_ROLE_PASSWORD_TEXT || role == ATSPI_ROLE_UNKNOWN || role == ATSPI_ROLE_INVALID) {
                if (error) { g_error_free(error); error = nullptr; }
                g_object_unref(ancestor);
                return reject("POLICY_BLOCKED");
            }
            auto *states = atspi_accessible_get_state_set(ancestor);
            if (depth == 0 && states) readOnly = atspi_state_set_contains(states, ATSPI_STATE_READ_ONLY)
                || !atspi_state_set_contains(states, ATSPI_STATE_EDITABLE);
            if (!states || atspi_state_set_contains(states, ATSPI_STATE_DEFUNCT)) {
                if (states) g_object_unref(states);
                g_object_unref(ancestor);
                return reject("ACCESSIBLE_DEFUNCT");
            }
            g_object_unref(states);
            if (role == ATSPI_ROLE_APPLICATION) { safe = true; g_object_unref(ancestor); break; }
            auto *parent = atspi_accessible_get_parent(ancestor, &error);
            g_object_unref(ancestor);
            ancestor = parent;
            if (error) { g_error_free(error); if (ancestor) g_object_unref(ancestor); return reject("POLICY_BLOCKED"); }
        }
        if (!safe) { if (ancestor) g_object_unref(ancestor); return reject("POLICY_BLOCKED"); }
        const auto role = atspi_accessible_get_role(target, &error);
        if (error) { g_error_free(error); return reject("POLICY_BLOCKED"); }
        auto *text = atspi_accessible_get_text_iface(target);
        if (!text) return reject("SELECT_UNAVAILABLE");
        const bool primaryRole = !error && (role == ATSPI_ROLE_TEXT || role == ATSPI_ROLE_ENTRY
            || role == ATSPI_ROLE_PARAGRAPH || role == ATSPI_ROLE_STATIC || role == ATSPI_ROLE_TERMINAL
            || role == ATSPI_ROLE_DOCUMENT_TEXT || role == ATSPI_ROLE_DOCUMENT_WEB);
        if (error) { g_error_free(error); g_object_unref(text); return reject("POLICY_BLOCKED"); }
        if (primaryOnly) {
            g_object_unref(text);
            return primaryRole && allowPrimary ? QJsonObject{{"primary_safe", true}, {"read_only", readOnly}} : reject("POLICY_BLOCKED");
        }
        const int count = atspi_text_get_n_selections(text, &error);
        if (error || count != 1) {
            const bool primarySafe = !error && count == 0 && allowPrimary && primaryRole;
            const bool emptyBaseline = !error && count == 0 && mode == ReadMode::Baseline;
            if (error) g_error_free(error);
            g_object_unref(text);
            if (emptyBaseline) return saveBaseline(target, -1, -1);
            if (primarySafe) return {{"primary_safe", true}, {"read_only", readOnly}};
            return reject("SELECTION_RANGE_UNSUPPORTED");
        }
        auto *range = atspi_text_get_selection(text, 0, &error);
        if (error || !range || range->start_offset < 0 || range->end_offset <= range->start_offset) {
            if (error) g_error_free(error);
            if (range) g_boxed_free(ATSPI_TYPE_RANGE, range);
            g_object_unref(text);
            return reject("SELECTION_RANGE_UNSUPPORTED");
        }
        const int start = range->start_offset;
        const int end = range->end_offset;
        g_boxed_free(ATSPI_TYPE_RANGE, range);
        if (end - start > 40000) { g_object_unref(text); return reject("SELECTION_TOO_LONG"); }
        if (mode == ReadMode::Baseline) {
            g_object_unref(text);
            return saveBaseline(target, start, end);
        }
        if (mode == ReadMode::Changed && (target != baselineTarget || (start == baselineStart && end == baselineEnd))) {
            g_object_unref(text);
            return reject("SELECTION_NOT_FRESH");
        }
        gchar *bytes = atspi_text_get_text(text, start, end, &error);
        QString selected;
        if (!error && bytes && g_utf8_validate(bytes, -1, nullptr)) selected = QString::fromUtf8(bytes);
        g_free(bytes);
        if (error || !validSelection(selected)) {
            const auto code = error ? QStringLiteral("SELECTION_INVALID") : selectionError(selected);
            if (error) g_error_free(error);
            g_object_unref(text);
            return reject(code);
        }
        auto *check = atspi_text_get_selection(text, 0, &error);
        const bool unchanged = !error && check && check->start_offset == start && check->end_offset == end;
        if (check) g_boxed_free(ATSPI_TYPE_RANGE, check);
        if (error) { g_error_free(error); error = nullptr; }
        g_object_unref(text);
        if (!unchanged) return reject("SELECTION_CHANGED");
        return {{"selection_id", QUuid::createUuid().toString(QUuid::WithoutBraces)}, {"text", selected},
            {"read_only", readOnly},
            {"pid", qint64(pid)}, {"start", start}, {"end", end}, {"capture_method", "atspi"},
            {"privacy", classify(selected) == Privacy::Normal ? "Normal" : "LocalOnly"},
            {"write_capability", "unsupported"}, {"offset_encoding", "atspi-native-unverified"}};
    }
    AtspiAccessible *hit(AtspiAccessible *node, int horizontal, int vertical, int &budget, qint64 deadline, bool &blocked)
    {
        if (!node) return nullptr;
        if (--budget < 0 || Accessibility::monotonicMs() > deadline) { blocked = true; return nullptr; }
        GError *error = nullptr;
        const auto role = atspi_accessible_get_role(node, &error);
        if (error || role == ATSPI_ROLE_PASSWORD_TEXT || role == ATSPI_ROLE_UNKNOWN || role == ATSPI_ROLE_INVALID) {
            if (error) g_error_free(error);
            blocked = true;
            return nullptr;
        }
        auto *states = atspi_accessible_get_state_set(node);
        const bool invalid = !states || atspi_state_set_contains(states, ATSPI_STATE_DEFUNCT);
        if (states) g_object_unref(states);
        if (invalid) { blocked = true; return nullptr; }
        auto *component = atspi_accessible_get_component_iface(node);
        if (component) {
            auto *child = atspi_component_get_accessible_at_point(component, horizontal, vertical, ATSPI_COORD_TYPE_SCREEN, &error);
            g_object_unref(component);
            if (error) {
                g_error_free(error);
                if (child) g_object_unref(child);
                blocked = true;
                return nullptr;
            }
            if (child && child != node) {
                auto *found = hit(child, horizontal, vertical, budget, deadline, blocked);
                g_object_unref(child);
                if (found || blocked) return found;
            } else if (child) g_object_unref(child);
        }
        const int count = atspi_accessible_get_child_count(node, &error);
        if (error) { g_error_free(error); blocked = true; return nullptr; }
        for (int index = 0; index < count && budget > 0 && Accessibility::monotonicMs() <= deadline; ++index) {
            auto *child = atspi_accessible_get_child_at_index(node, index, &error);
            if (error) { g_error_free(error); blocked = true; return nullptr; }
            auto *bounds = child ? atspi_accessible_get_component_iface(child) : nullptr;
            auto *rect = bounds ? atspi_component_get_extents(bounds, ATSPI_COORD_TYPE_SCREEN, &error) : nullptr;
            const bool contains = !error && rect && horizontal >= rect->x && vertical >= rect->y && horizontal < rect->x + rect->width && vertical < rect->y + rect->height;
            const bool failed = error;
            if (error) { g_error_free(error); error = nullptr; }
            if (rect) g_boxed_free(ATSPI_TYPE_RECT, rect);
            if (bounds) g_object_unref(bounds);
            auto *found = contains && !failed ? hit(child, horizontal, vertical, budget, deadline, blocked) : nullptr;
            if (child) g_object_unref(child);
            if (failed) blocked = true;
            if (found || blocked) return found;
            if (contains) break;
        }
        if (budget <= 0 || Accessibility::monotonicMs() > deadline) { blocked = true; return nullptr; }
        auto *text = atspi_accessible_get_text_iface(node);
        if (text) { g_object_unref(text); return ATSPI_ACCESSIBLE(g_object_ref(node)); }
        return nullptr;
    }
    void findTerminal(AtspiAccessible *node, int horizontal, int vertical, int &budget, qint64 deadline,
        bool enclosed, bool deepinTerminal, AtspiAccessible *&found, bool &ambiguous)
    {
        if (!node || --budget < 0 || ambiguous || Accessibility::monotonicMs() > deadline) return;
        GError *error = nullptr;
        const auto role = atspi_accessible_get_role(node, &error);
        if (error) { g_error_free(error); ambiguous = true; return; }
        if (role == ATSPI_ROLE_PASSWORD_TEXT || role == ATSPI_ROLE_UNKNOWN || role == ATSPI_ROLE_INVALID) {
            ambiguous = true;
            return;
        }
        auto *component = atspi_accessible_get_component_iface(node);
        auto *rect = component ? atspi_component_get_extents(component, ATSPI_COORD_TYPE_SCREEN, &error) : nullptr;
        if (error) { g_error_free(error); error = nullptr; ambiguous = true; }
        if (rect && rect->width > 0 && rect->height > 0
            && (role == ATSPI_ROLE_FRAME || role == ATSPI_ROLE_WINDOW || role == ATSPI_ROLE_DIALOG)) {
            const bool contains = horizontal >= rect->x && vertical >= rect->y
                && horizontal < rect->x + rect->width && vertical < rect->y + rect->height;
            g_boxed_free(ATSPI_TYPE_RECT, rect);
            if (component) g_object_unref(component);
            if (!contains) return;
            enclosed = true;
        } else {
            if (rect) g_boxed_free(ATSPI_TYPE_RECT, rect);
            if (component) g_object_unref(component);
        }
        auto *text = role == ATSPI_ROLE_TERMINAL || (deepinTerminal && role == ATSPI_ROLE_TEXT)
            ? atspi_accessible_get_text_iface(node) : nullptr;
        if (enclosed && text) {
            g_object_unref(text);
            if (found) { g_object_unref(found); found = nullptr; ambiguous = true; }
            else found = ATSPI_ACCESSIBLE(g_object_ref(node));
            return;
        }
        if (text) g_object_unref(text);
        const int count = atspi_accessible_get_child_count(node, &error);
        if (error) { g_error_free(error); ambiguous = true; return; }
        for (int index = 0; index < count && budget > 0 && !ambiguous; ++index) {
            auto *child = atspi_accessible_get_child_at_index(node, index, &error);
            if (error) { g_error_free(error); error = nullptr; ambiguous = true; continue; }
            findTerminal(child, horizontal, vertical, budget, deadline, enclosed, deepinTerminal, found, ambiguous);
            if (child) g_object_unref(child);
        }
    }
    QJsonObject readAtPoint(qint64 pid, int horizontal, int vertical, ReadMode mode = ReadMode::Primary)
    {
        auto *desktop = atspi_get_desktop(0);
        if (!desktop) return {{"error", "A11Y_UNAVAILABLE"}};
        GError *error = nullptr;
        const int count = atspi_accessible_get_child_count(desktop, &error);
        if (error) { g_error_free(error); error = nullptr; }
        QJsonObject result{{"error", "A11Y_TARGET_UNAVAILABLE"}};
        const auto deadline = Accessibility::monotonicMs() + 1000;
        for (int index = 0; index < count && Accessibility::monotonicMs() < deadline; ++index) {
            auto *application = atspi_accessible_get_child_at_index(desktop, index, &error);
            if (error) { g_error_free(error); error = nullptr; continue; }
            const auto applicationPid = application ? atspi_accessible_get_process_id(application, &error) : 0;
            if (!error && relatedProcess(applicationPid, pid)) {
                result = {{"error", "SAFE_TARGET_UNAVAILABLE"}};
                int budget = 128;
                bool blocked = false;
                auto *target = hit(application, horizontal, vertical, budget, deadline, blocked);
                if (blocked) result = {{"error", "POLICY_BLOCKED"}};
                bool primaryOnly = false;
                if (!target && !blocked && mode == ReadMode::Primary) {
                    AtspiAccessible *terminal = nullptr;
                    bool ambiguous = false;
                    budget = 128;
                    const auto executable = QFileInfo(QString("/proc/%1/exe").arg(pid)).symLinkTarget();
                    const auto installed = QFileInfo("/usr/bin/deepin-terminal").canonicalFilePath();
                    findTerminal(application, horizontal, vertical, budget, deadline, false,
                        !installed.isEmpty() && executable == installed, terminal, ambiguous);
                    if (!ambiguous && budget > 0 && Accessibility::monotonicMs() < deadline && terminal) {
                        target = terminal;
                        primaryOnly = true;
                    }
                    else if (terminal) g_object_unref(terminal);
                }
                if (target) { result = read(target, pid, mode, primaryOnly); g_object_unref(target); }
            }
            if (error) { g_error_free(error); error = nullptr; }
            if (application) g_object_unref(application);
            if (result.contains("text") || result.contains("primary_safe") || result.contains("baseline")
                || result.value("error") == "POLICY_BLOCKED" || result.value("error") == "ACCESSIBLE_DEFUNCT") break;
        }
        g_object_unref(desktop);
        return result;
    }
#ifdef SELECTION_TEST_PROBE
    AtspiAccessible *find(AtspiAccessible *node, const QString &control, int &budget, qint64 deadline, bool passwordPoint)
    {
        if (!node || --budget < 0 || Accessibility::monotonicMs() > deadline) return nullptr;
        GError *error = nullptr;
        gchar *name = passwordPoint ? nullptr : atspi_accessible_get_name(node, &error);
        const bool matches = passwordPoint ? atspi_accessible_get_role(node, &error) == ATSPI_ROLE_PASSWORD_TEXT
            : !error && name && QString::fromUtf8(name) == control;
        g_free(name);
        if (error) { g_error_free(error); return nullptr; }
        if (matches) return ATSPI_ACCESSIBLE(g_object_ref(node));
        const int children = atspi_accessible_get_child_count(node, &error);
        if (error) { g_error_free(error); return nullptr; }
        for (int index = 0; index < children && budget > 0; ++index) {
            auto *child = atspi_accessible_get_child_at_index(node, index, &error);
            if (error) { g_error_free(error); error = nullptr; continue; }
            auto *found = find(child, control, budget, deadline, passwordPoint);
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
    backend.resetBaseline();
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
        backend_->resetBaseline();
    });
}
void Accessibility::beginCapture(qint64 pid, qint64 since, const QString &candidate, int horizontal, int vertical)
{
    if (!ready_) return;
    enqueue(backend_->context, [this, pid, since, candidate, horizontal, vertical] {
        auto *backend = backend_;
        backend->resetBaseline();
        if (!backend->enabled) return;
        backend->baselineCandidate = candidate;
        backend->baselineSince = since;
        const auto result = backend->readAtPoint(pid, horizontal, vertical, Backend::ReadMode::Baseline);
        const bool available = result.value("baseline").toBool();
        Log::write(Log::Level::Debug, "capture.atspi.baseline", {{"available", available},
            {"code", available ? "BASELINE_READY" : result.value("error").toString()}});
#ifdef SELECTION_TEST_PROBE
        emit baselinePrepared(candidate, available);
#endif
    });
}
void Accessibility::cancelCapture()
{
    if (ready_) enqueue(backend_->context, [this] { backend_->resetBaseline(); });
}
void Accessibility::capture(qint64 pid, qint64 since, const QString &candidate, int horizontal, int vertical, bool primaryFresh)
{
    if (!ready_) { emit captured(candidate, {{"error", "A11Y_UNAVAILABLE"}}); return; }
    enqueue(backend_->context, [this, pid, since, candidate, horizontal, vertical, primaryFresh] {
        auto *backend = backend_;
        Log::write(Log::Level::Debug, "capture.atspi.freshness", {{"available", backend->source != nullptr},
            {"success", backend->selectedAt >= since && monotonicMs() - backend->selectedAt <= 1500},
            {"elapsed_ms", backend->selectedAt ? monotonicMs() - backend->selectedAt : -1}});
        auto result = backend->enabled && backend->selectedAt >= since && monotonicMs() - backend->selectedAt <= 1500
            ? backend->read(backend->source, pid) : QJsonObject{{"error", "SELECTION_NOT_FRESH"}};
        const auto code = result.value("error").toString();
        if (backend->enabled && code != "POLICY_BLOCKED" && code != "TARGET_INVALIDATED" && code != "ACCESSIBLE_DEFUNCT" && !result.contains("text")) {
            const bool baselineMatches = backend->baselineTarget && backend->baselineCandidate == candidate && backend->baselineSince == since;
            if (primaryFresh || baselineMatches) {
                result = backend->readAtPoint(pid, horizontal, vertical,
                    primaryFresh ? Backend::ReadMode::Primary : Backend::ReadMode::Changed);
                Log::write(Log::Level::Debug, "capture.atspi.active", {{"success", result.contains("text") || result.contains("primary_safe")},
                    {"code", result.contains("text") ? "ACTIVE_SELECTION_READY" : result.value("error").toString("PRIMARY_SAFE")}});
            }
        }
        emit captured(candidate, result);
    });
}
#ifdef SELECTION_TEST_PROBE
void Accessibility::suppressSelectionEvents()
{
    if (ready_) enqueue(backend_->context, [this] {
        atspi_event_listener_deregister(backend_->listener, "object:text-selection-changed", nullptr);
        backend_->resetSource();
        backend_->selectedAt = 0;
    });
}
void Accessibility::probePoint(qint64 pid, int horizontal, int vertical)
{
    if (!ready_) { emit captured("probe", {{"error", "A11Y_UNAVAILABLE"}}); return; }
    enqueue(backend_->context, [this, pid, horizontal, vertical] {
        auto result = backend_->readAtPoint(pid, horizontal, vertical);
        emit captured("probe", result);
    });
}
void Accessibility::probe(qint64 pid, const QString &control, bool passwordPoint)
{
    if (!ready_) { emit captured("probe", {{"error", "A11Y_UNAVAILABLE"}}); return; }
    enqueue(backend_->context, [this, pid, control, passwordPoint] {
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
                target = backend_->find(application, control, budget, monotonicMs() + 2000, passwordPoint);
            }
            if (error) { g_error_free(error); error = nullptr; }
            if (application) g_object_unref(application);
        }
        QJsonObject result;
        if (passwordPoint) {
            auto *component = target ? atspi_accessible_get_component_iface(target) : nullptr;
            auto *rect = component ? atspi_component_get_extents(component, ATSPI_COORD_TYPE_SCREEN, &error) : nullptr;
            if (!error && rect && rect->width > 0 && rect->height > 0)
                result = {{"x", rect->x + rect->width / 2}, {"y", rect->y + rect->height / 2}};
            else result = {{"error", "SELECT_UNAVAILABLE"}};
            if (rect) g_boxed_free(ATSPI_TYPE_RECT, rect);
            if (component) g_object_unref(component);
            if (error) g_error_free(error);
        } else result = backend_->read(target, pid);
        if (target) g_object_unref(target);
        if (desktop) g_object_unref(desktop);
        emit captured("probe", result);
    });
}
#endif
}
