#include "primaryselection.h"
#include "domain/processidentity.h"
#include "diagnostics/logging.h"
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <xcb/res.h>
#include <xcb/xfixes.h>

namespace Selection {
static qint64 monotonicNow()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
static xcb_atom_t intern(xcb_connection_t *connection, const char *name)
{
    const auto length = static_cast<uint16_t>(std::strlen(name));
    auto *reply = xcb_intern_atom_reply(connection, xcb_intern_atom(connection, false, length, name), nullptr);
    const auto atom = reply ? reply->atom : xcb_atom_t(XCB_ATOM_NONE);
    std::free(reply);
    return atom;
}
PrimarySelection::PrimarySelection(xcb_connection_t *connection, xcb_window_t root)
    : connection_(connection), root_(root)
{
    if (!connection_ || !root_ || !xcb_get_extension_data(connection_, &xcb_xfixes_id)->present
        || !xcb_get_extension_data(connection_, &xcb_res_id)->present) return;
    auto *version = xcb_xfixes_query_version_reply(connection_, xcb_xfixes_query_version(connection_, 5, 0), nullptr);
    if (!version) return;
    std::free(version);
    auto *resourceVersion = xcb_res_query_version_reply(connection_, xcb_res_query_version(connection_, 1, 2), nullptr);
    if (!resourceVersion || resourceVersion->server_major < 1
        || (resourceVersion->server_major == 1 && resourceVersion->server_minor < 2)) {
        std::free(resourceVersion);
        return;
    }
    std::free(resourceVersion);
    primary_ = intern(connection_, "PRIMARY");
    utf8_ = intern(connection_, "UTF8_STRING");
    property_ = intern(connection_, "AI_SELECTION_PRIMARY");
    if (!primary_ || !utf8_ || !property_) return;
    const auto *extension = xcb_get_extension_data(connection_, &xcb_xfixes_id);
    fixesEventBase_ = extension->first_event;
    requestWindow_ = xcb_generate_id(connection_);
    xcb_create_window(connection_, XCB_COPY_FROM_PARENT, requestWindow_, root_, 0, 0, 1, 1, 0,
        XCB_WINDOW_CLASS_INPUT_ONLY, XCB_COPY_FROM_PARENT, 0, nullptr);
    xcb_xfixes_select_selection_input(connection_, root_, primary_, XCB_XFIXES_SELECTION_EVENT_MASK_SET_SELECTION_OWNER
        | XCB_XFIXES_SELECTION_EVENT_MASK_SELECTION_WINDOW_DESTROY | XCB_XFIXES_SELECTION_EVENT_MASK_SELECTION_CLIENT_CLOSE);
    auto *owner = xcb_get_selection_owner_reply(connection_, xcb_get_selection_owner(connection_, primary_), nullptr);
    if (owner) {
        updateOwner(owner->owner, XCB_CURRENT_TIME, monotonicNow());
        std::free(owner);
    }
    xcb_flush(connection_);
}
PrimarySelection::~PrimarySelection()
{
    pendingCallback_ = {};
    if (connection_ && requestWindow_) xcb_destroy_window(connection_, requestWindow_);
}
bool PrimarySelection::available() const { return requestWindow_ && primary_ && utf8_ && property_; }
void PrimarySelection::arm(xcb_timestamp_t timestamp)
{
    baseline_ = revision_;
    const bool newerPress = pressTimestamp_ == XCB_CURRENT_TIME || qint32(timestamp - pressTimestamp_) > 0;
    if (timestamp != XCB_CURRENT_TIME && ownerTimestamp_ != XCB_CURRENT_TIME && newerPress
        && revision_ > armedRevision_ && qint32(ownerTimestamp_ - timestamp) >= 0) {
        baseline_ = revision_ - 1;
        Log::write(Log::Level::Debug, "capture.primary.ordered", {{"code", "PRIMARY_PREOBSERVED_REVISION"}});
    }
    armedRevision_ = revision_;
    pressTimestamp_ = timestamp;
}
void PrimarySelection::cancel()
{
    pendingCallback_ = {};
    pendingPid_ = 0;
    pendingRevision_ = 0;
    if (!available()) return;
    xcb_destroy_window(connection_, requestWindow_);
    requestWindow_ = xcb_generate_id(connection_);
    xcb_create_window(connection_, XCB_COPY_FROM_PARENT, requestWindow_, root_, 0, 0, 1, 1, 0,
        XCB_WINDOW_CLASS_INPUT_ONLY, XCB_COPY_FROM_PARENT, 0, nullptr);
    xcb_flush(connection_);
}
qint64 PrimarySelection::ownerPid(xcb_window_t owner) const
{
    if (!owner) return 0;
    const xcb_res_client_id_spec_t spec{owner, XCB_RES_CLIENT_ID_MASK_CLIENT_XID | XCB_RES_CLIENT_ID_MASK_LOCAL_CLIENT_PID};
    auto *reply = xcb_res_query_client_ids_reply(connection_, xcb_res_query_client_ids(connection_, 1, &spec), nullptr);
    if (!reply) return 0;
    qint64 result = 0;
    auto iterator = xcb_res_query_client_ids_ids_iterator(reply);
    while (iterator.rem > 0) {
        const auto *value = iterator.data;
        if (value->spec.mask & XCB_RES_CLIENT_ID_MASK_LOCAL_CLIENT_PID) {
            const auto *ids = xcb_res_client_id_value_value(value);
            if (ids && value->length > 0) result = ids[0];
        }
        xcb_res_client_id_value_next(&iterator);
    }
    std::free(reply);
    return result;
}
bool PrimarySelection::updateOwner(xcb_window_t owner, xcb_timestamp_t timestamp, qint64 changedAt)
{
    if (owner == owner_ && timestamp == ownerTimestamp_) return false;
    ++revision_;
    owner_ = owner;
    ownerTimestamp_ = timestamp;
    ownerChangedAt_ = changedAt;
    ownerPid_ = ownerPid(owner);
    return true;
}
bool PrimarySelection::freshFor(qint64 pid, qint64 since) const
{
    return freshnessStatus(pid, since) == "PRIMARY_FRESH";
}
QString PrimarySelection::freshnessStatus(qint64 pid, qint64 since) const
{
    if (!available()) return "PRIMARY_UNAVAILABLE";
    if (!owner_) return "PRIMARY_NO_OWNER";
    if (revision_ <= baseline_) return "PRIMARY_REVISION_UNCHANGED";
    const bool timestampFresh = pressTimestamp_ == XCB_CURRENT_TIME
        ? ownerChangedAt_ >= since
        : ownerTimestamp_ != XCB_CURRENT_TIME && qint32(ownerTimestamp_ - pressTimestamp_) >= 0;
    if (!timestampFresh) return "PRIMARY_TIMESTAMP_STALE";
    if (ownerPid_ <= 0) return "PRIMARY_IDENTITY_UNAVAILABLE";
    if (!relatedProcess(ownerPid_, pid)) return "PRIMARY_IDENTITY_MISMATCH";
    return "PRIMARY_FRESH";
}
bool PrimarySelection::request(qint64 pid, qint64 since, std::function<void(const QString &)> callback)
{
    if (!freshFor(pid, since) || pendingCallback_) return false;
    pendingPid_ = pid;
    pendingSince_ = since;
    pendingRevision_ = revision_;
    pendingCallback_ = std::move(callback);
    xcb_delete_property(connection_, requestWindow_, property_);
    xcb_convert_selection(connection_, requestWindow_, primary_, utf8_, property_, XCB_CURRENT_TIME);
    xcb_flush(connection_);
    Log::write(Log::Level::Debug, "capture.primary.convert.request");
    return true;
}
bool PrimarySelection::handle(const xcb_generic_event_t *event)
{
    if (!event || !available()) return false;
    const auto type = event->response_type & ~0x80;
    if (type == fixesEventBase_ + XCB_XFIXES_SELECTION_NOTIFY) {
        if (event->response_type & 0x80) return true;
        const auto *selection = reinterpret_cast<const xcb_xfixes_selection_notify_event_t *>(event);
        if (selection->selection == primary_ && (selection->subtype == XCB_XFIXES_SELECTION_EVENT_SET_SELECTION_OWNER
                || selection->subtype == XCB_XFIXES_SELECTION_EVENT_SELECTION_WINDOW_DESTROY
                || selection->subtype == XCB_XFIXES_SELECTION_EVENT_SELECTION_CLIENT_CLOSE)) {
            const bool changed = updateOwner(selection->owner, selection->selection_timestamp, monotonicNow());
            Log::write(Log::Level::Debug, "capture.primary.owner", {{"x11_timestamp", double(selection->timestamp)},
                {"selection_timestamp", double(selection->selection_timestamp)}, {"success", changed}});
            if (changed) emit ownerChanged();
        }
        return true;
    }
    if (type != XCB_SELECTION_NOTIFY) return false;
    const auto *notify = reinterpret_cast<const xcb_selection_notify_event_t *>(event);
    if (notify->requestor != requestWindow_ || notify->selection != primary_ || !pendingCallback_) return false;
    QString result;
    auto *owner = xcb_get_selection_owner_reply(connection_, xcb_get_selection_owner(connection_, primary_), nullptr);
    const bool unchanged = owner && owner->owner == owner_ && revision_ == pendingRevision_;
    std::free(owner);
    if (notify->target == utf8_ && notify->property == property_ && unchanged && freshFor(pendingPid_, pendingSince_)) {
        auto *reply = xcb_get_property_reply(connection_, xcb_get_property(connection_, false, requestWindow_, property_, utf8_, 0, 40961), nullptr);
        if (reply && !reply->bytes_after && reply->format == 8 && reply->type == utf8_
            && xcb_get_property_value_length(reply) <= 160 * 1024) {
            const QByteArray bytes(static_cast<const char *>(xcb_get_property_value(reply)), xcb_get_property_value_length(reply));
            const auto decoded = QString::fromUtf8(bytes);
            if (decoded.toUtf8() == bytes) result = decoded;
        }
        std::free(reply);
    }
    auto callback = std::move(pendingCallback_);
    pendingPid_ = 0;
    pendingSince_ = 0;
    xcb_delete_property(connection_, requestWindow_, property_);
    Log::write(Log::Level::Debug, "capture.primary.convert.reply", {{"success", !result.isEmpty()}});
    callback(result);
    return true;
}
}
