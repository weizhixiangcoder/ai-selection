#include "x11gesture.h"
#include <X11/Xlib.h>
#include <X11/Xproto.h>
#include <X11/keysym.h>
#include <X11/extensions/record.h>
#include <chrono>
#include <cstring>
#include <poll.h>
#include <cerrno>

namespace Selection {
static_assert(sizeof(xEvent) == 32);
struct X11GestureSource::Backend {
    X11GestureSource *source;
    bool ready = false;
    bool ended = false;
    unsigned int escapeKey = 0;
    static void callback(XPointer closure, XRecordInterceptData *data)
    {
        auto *backend = reinterpret_cast<Backend *>(closure);
        if (data) {
            backend->process(data);
            XRecordFreeData(data);
        }
    }
    void process(const XRecordInterceptData *data)
    {
        if (data->category == XRecordStartOfData) {
            ready = true;
            emit source->monitorReady(true);
            return;
        }
        if (data->category == XRecordEndOfData) { ended = true; return; }
        if (data->category != XRecordFromServer || !data->data || data->client_swapped || source->stopping_.load()) return;
        const auto bytes = size_t(data->data_len) * 4;
        for (size_t offset = 0; offset + sizeof(xEvent) <= bytes; offset += sizeof(xEvent)) {
            xEvent event{};
            std::memcpy(&event, data->data + offset, sizeof(event));
            if (event.u.u.type & 0x80) continue;
            const auto type = event.u.u.type;
            if (type == KeyPress && escapeKey && event.u.u.detail == escapeKey) { emit source->escapePressed(); continue; }
            if (type != ButtonPress && type != ButtonRelease) continue;
            const int button = event.u.u.detail;
            const auto observedAt = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now().time_since_epoch()).count();
            if (type == ButtonPress)
                emit source->buttonPress(button, event.u.keyButtonPointer.rootX, event.u.keyButtonPointer.rootY,
                                         event.u.keyButtonPointer.time, observedAt);
            else
                emit source->buttonRelease(button, event.u.keyButtonPointer.rootX, event.u.keyButtonPointer.rootY,
                                           event.u.keyButtonPointer.time, observedAt);
        }
    }
};
X11GestureSource::X11GestureSource(QObject *parent) : QThread(parent) {}
X11GestureSource::~X11GestureSource()
{
    stopMonitoring();
    wait();
}
void X11GestureSource::stopMonitoring() { stopping_.store(true); }
void X11GestureSource::run()
{
    Display *recordDisplay = XOpenDisplay(nullptr);
    Display *controlDisplay = XOpenDisplay(nullptr);
    XRecordContext context = 0;
    XRecordRange *range = nullptr;
    XRecordRange *escapeRange = nullptr;
    Backend backend{this};
    bool initialized = false;
    if (recordDisplay && controlDisplay) {
        int major = 0;
        int minor = 0;
        if (XRecordQueryVersion(controlDisplay, &major, &minor)) {
            range = XRecordAllocRange();
            if (range) {
                range->device_events.first = ButtonPress;
                range->device_events.last = ButtonRelease;
                backend.escapeKey = XKeysymToKeycode(controlDisplay, XK_Escape);
                escapeRange = backend.escapeKey ? XRecordAllocRange() : nullptr;
                if (escapeRange) {
                    escapeRange->device_events.first = KeyPress;
                    escapeRange->device_events.last = KeyPress;
                }
                XRecordRange *ranges[] = {range, escapeRange};
                XRecordClientSpec clients = XRecordAllClients;
                context = XRecordCreateContext(controlDisplay, 0, &clients, 1, ranges, escapeRange ? 2 : 1);
                XSync(controlDisplay, False);
                initialized = context && !stopping_.load()
                    && XRecordEnableContextAsync(recordDisplay, context, Backend::callback, reinterpret_cast<XPointer>(&backend));
            }
        }
    }
    if (initialized) {
        while (!stopping_.load() && !backend.ended) {
            pollfd descriptor{ConnectionNumber(recordDisplay), POLLIN, 0};
            const auto result = poll(&descriptor, 1, 50);
            if (result < 0 && errno != EINTR) break;
            if (descriptor.revents & (POLLERR | POLLHUP | POLLNVAL)) break;
            if (result > 0 && descriptor.revents & POLLIN) XRecordProcessReplies(recordDisplay);
        }
        XRecordDisableContext(controlDisplay, context);
        XSync(controlDisplay, False);
    }
    if (!backend.ready || !stopping_.load()) emit monitorReady(false);
    if (controlDisplay && context) XRecordFreeContext(controlDisplay, context);
    if (range) XFree(range);
    if (escapeRange) XFree(escapeRange);
    if (recordDisplay) XCloseDisplay(recordDisplay);
    if (controlDisplay) XCloseDisplay(controlDisplay);
}
}
