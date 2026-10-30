#include "x11selectionsource.h"
#include <QFile>
#include <QFileInfo>
#include <cstdlib>
#include <limits>
#include <xcb/res.h>

namespace Selection {
static xcb_atom_t pidAtom(xcb_connection_t *connection)
{
    const char name[] = "_NET_WM_PID";
    auto *reply = xcb_intern_atom_reply(connection, xcb_intern_atom(connection, false, sizeof(name) - 1, name), nullptr);
    const auto result = reply ? reply->atom : xcb_atom_t(XCB_ATOM_NONE);
    std::free(reply);
    return result;
}
static bool sameIdentity(const X11SourceIdentity &first, const X11SourceIdentity &second)
{
    return first.pid > 0 && first.pid == second.pid && first.window == second.window
        && first.executable == second.executable && first.startTime == second.startTime;
}
static bool viewable(xcb_connection_t *connection, xcb_window_t window)
{
    auto *reply = xcb_get_window_attributes_reply(connection, xcb_get_window_attributes(connection, window), nullptr);
    const bool visible = reply && reply->map_state == XCB_MAP_STATE_VIEWABLE;
    std::free(reply);
    return visible;
}
static qint64 clientPid(xcb_connection_t *connection, xcb_window_t window)
{
    const auto *extension = xcb_get_extension_data(connection, &xcb_res_id);
    if (!extension || !extension->present) return 0;
    const xcb_res_client_id_spec_t specification{window, XCB_RES_CLIENT_ID_MASK_LOCAL_CLIENT_PID};
    auto *reply = xcb_res_query_client_ids_reply(connection, xcb_res_query_client_ids(connection, 1, &specification), nullptr);
    qint64 result = 0;
    if (reply) {
        auto iterator = xcb_res_query_client_ids_ids_iterator(reply);
        while (iterator.rem) {
            const auto *value = iterator.data;
            if (value->spec.mask & XCB_RES_CLIENT_ID_MASK_LOCAL_CLIENT_PID) {
                const auto *values = xcb_res_client_id_value_value(value);
                if (values && value->length == sizeof(quint32)) result = values[0];
            }
            xcb_res_client_id_value_next(&iterator);
        }
    }
    std::free(reply);
    return result;
}
X11SourceIdentity X11SelectionSource::identity(xcb_connection_t *connection, xcb_window_t window, bool verifyClient)
{
    X11SourceIdentity result;
    if (!connection || !window || xcb_connection_has_error(connection)) return result;
    auto *property = xcb_get_property_reply(connection,
        xcb_get_property(connection, false, window, pidAtom(connection), XCB_ATOM_CARDINAL, 0, 1), nullptr);
    if (property && property->type == XCB_ATOM_CARDINAL && property->format == 32
        && !property->bytes_after && xcb_get_property_value_length(property) == 4)
        result.pid = *static_cast<const quint32 *>(xcb_get_property_value(property));
    std::free(property);
    if (result.pid <= 0) return {};
    if (verifyClient && clientPid(connection, window) != result.pid) return {};
    result.executable = QFileInfo(QString("/proc/%1/exe").arg(result.pid)).symLinkTarget();
    QFile stat(QString("/proc/%1/stat").arg(result.pid));
    if (!stat.open(QIODevice::ReadOnly)) return {};
    const auto bytes = stat.readAll();
    const auto fields = bytes.mid(bytes.lastIndexOf(')') + 2).split(' ');
    if (fields.size() > 19) result.startTime = QString::fromLatin1(fields.at(19));
    if (result.executable.isEmpty() || result.startTime.isEmpty()) return {};
    result.window = window;
    return result;
}
X11SelectionSource::X11SelectionSource(xcb_connection_t *connection, xcb_window_t root)
    : connection_(connection), root_(root) { }
X11SelectionSource::~X11SelectionSource() { clear(); }
void X11SelectionSource::clear()
{
    if (connection_ && !xcb_connection_has_error(connection_)) {
        const quint32 mask = 0;
        for (const auto window : path_) xcb_change_window_attributes(connection_, window, XCB_CW_EVENT_MASK, &mask);
        xcb_flush(connection_);
    }
    host_ = {};
    document_ = {};
    path_.clear();
}
bool X11SelectionSource::bind(xcb_window_t host, int horizontal, int vertical)
{
    clear();
    if (!connection_ || !host || xcb_connection_has_error(connection_)) return false;
    const quint32 mask = XCB_EVENT_MASK_STRUCTURE_NOTIFY | XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY | XCB_EVENT_MASK_PROPERTY_CHANGE;
    path_.append(host);
    xcb_change_window_attributes(connection_, host, XCB_CW_EVENT_MASK, &mask);
    host_ = identity(connection_, host, true);
    if (!host_.pid) { clear(); return false; }
    document_ = host_;
    auto window = host;
    QVector<qint64> clients{host_.pid};
    if (horizontal < std::numeric_limits<int16_t>::min() || horizontal > std::numeric_limits<int16_t>::max()
        || vertical < std::numeric_limits<int16_t>::min() || vertical > std::numeric_limits<int16_t>::max()) { clear(); return false; }
    for (int depth = 0; window && depth < 32; ++depth) {
        if (window != host) {
            path_.append(window);
            xcb_change_window_attributes(connection_, window, XCB_CW_EVENT_MASK, &mask);
        }
        if (!viewable(connection_, window)) { clear(); return false; }
        const auto actualPid = clientPid(connection_, window);
        if (actualPid <= 0) { clear(); return false; }
        const auto candidate = identity(connection_, window, false);
        if ((candidate.pid && candidate.pid != actualPid)
            || (actualPid != document_.pid && !candidate.pid)) { clear(); return false; }
        if (actualPid != clients.last()) {
            if (clients.contains(actualPid)) { clear(); return false; }
            clients.append(actualPid);
        }
        if (actualPid != document_.pid) {
            const auto verified = identity(connection_, window, true);
            if (!verified.pid) { clear(); return false; }
            document_ = verified;
        }
        auto *translation = xcb_translate_coordinates_reply(connection_,
            xcb_translate_coordinates(connection_, root_, window, horizontal, vertical), nullptr);
        auto *geometry = xcb_get_geometry_reply(connection_, xcb_get_geometry(connection_, window), nullptr);
        const auto child = translation ? translation->child : xcb_window_t(XCB_WINDOW_NONE);
        const bool inside = translation && translation->same_screen && geometry && translation->dst_x >= 0
            && translation->dst_y >= 0 && translation->dst_x < geometry->width && translation->dst_y < geometry->height;
        std::free(translation);
        std::free(geometry);
        if (!inside) { clear(); return false; }
        if (!child) {
            if (!valid()) { clear(); return false; }
            xcb_flush(connection_);
            return true;
        }
        window = child;
    }
    clear();
    return false;
}
bool X11SelectionSource::valid() const
{
    if (!sameIdentity(host_, identity(connection_, host_.window, true))
        || !sameIdentity(document_, identity(connection_, document_.window, embedded()))) return false;
    QVector<xcb_get_window_attributes_cookie_t> attributes;
    QVector<xcb_query_tree_cookie_t> ancestry;
    for (const auto window : path_) attributes.append(xcb_get_window_attributes(connection_, window));
    for (qsizetype index = 1; index < path_.size(); ++index)
        ancestry.append(xcb_query_tree(connection_, path_.at(index)));
    bool matches = true;
    for (const auto cookie : attributes) {
        auto *reply = xcb_get_window_attributes_reply(connection_, cookie, nullptr);
        if (!reply || reply->map_state != XCB_MAP_STATE_VIEWABLE) matches = false;
        std::free(reply);
    }
    for (qsizetype index = 1; index < path_.size(); ++index) {
        auto *reply = xcb_query_tree_reply(connection_, ancestry.at(index - 1), nullptr);
        if (!reply || reply->parent != path_.at(index - 1)) matches = false;
        std::free(reply);
    }
    return matches;
}
bool X11SelectionSource::embedded() const { return document_.window && document_.window != host_.window; }
bool X11SelectionSource::wpsWriter() const
{
    if (!embedded() || !valid()) return false;
    auto *reply = xcb_get_property_reply(connection_,
        xcb_get_property(connection_, false, document_.window, XCB_ATOM_WM_CLASS, XCB_ATOM_STRING, 0, 64), nullptr);
    bool matches = false;
    if (reply && reply->type == XCB_ATOM_STRING && reply->format == 8 && !reply->bytes_after
        && xcb_get_property_value_length(reply) <= 256) {
        const QByteArray windowClass(static_cast<const char *>(xcb_get_property_value(reply)), xcb_get_property_value_length(reply));
        matches = matchesWpsWriter(host_, document_, windowClass);
    }
    std::free(reply);
    return matches;
}
bool X11SelectionSource::matchesWpsWriter(const X11SourceIdentity &host, const X11SourceIdentity &document, const QByteArray &windowClass)
{
    return host.pid > 0 && document.pid > 0 && host.pid != document.pid
        && host.window && document.window && host.window != document.window
        && !host.startTime.isEmpty() && !document.startTime.isEmpty()
        && host.executable == "/opt/kingsoft/wps-office/office6/wpsoffice"
        && document.executable == "/opt/kingsoft/wps-office/office6/wps"
        && windowClass == QByteArray("wps\0wps\0", 8);
}
bool X11SelectionSource::watches(xcb_window_t window) const { return host_.window == window || path_.contains(window); }
bool X11SelectionSource::containsPoint(int horizontal, int vertical) const
{
    if (!document_.window || horizontal < std::numeric_limits<int16_t>::min()
        || horizontal > std::numeric_limits<int16_t>::max() || vertical < std::numeric_limits<int16_t>::min()
        || vertical > std::numeric_limits<int16_t>::max()) return false;
    bool foundDocument = false;
    auto window = host_.window;
    for (int depth = 0; window && depth < 32; ++depth) {
        if (!viewable(connection_, window)) return false;
        if (window == document_.window) foundDocument = true;
        if (foundDocument && clientPid(connection_, window) != document_.pid) return false;
        const auto translationCookie = xcb_translate_coordinates(connection_, root_, window, horizontal, vertical);
        const auto geometryCookie = xcb_get_geometry(connection_, window);
        auto *translation = xcb_translate_coordinates_reply(connection_, translationCookie, nullptr);
        auto *geometry = xcb_get_geometry_reply(connection_, geometryCookie, nullptr);
        const auto child = translation ? translation->child : xcb_window_t(XCB_WINDOW_NONE);
        const bool inside = translation && translation->same_screen && geometry && translation->dst_x >= 0
            && translation->dst_y >= 0 && translation->dst_x < geometry->width && translation->dst_y < geometry->height;
        std::free(translation);
        std::free(geometry);
        if (!inside) return false;
        if (!child) return foundDocument;
        window = child;
    }
    return false;
}
const X11SourceIdentity &X11SelectionSource::host() const { return host_; }
const X11SourceIdentity &X11SelectionSource::document() const { return document_; }
}
