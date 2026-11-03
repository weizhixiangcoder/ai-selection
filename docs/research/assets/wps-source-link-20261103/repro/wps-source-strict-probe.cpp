#include "fcitx-bridge/bridge.h"
#include <fcitx/event.h>
#include <fcitx-utils/capabilityflags.h>
#include <fcitx/addonmanager.h>
#include <fcitx/addonfactory.h>
#include <fcitx/inputcontextmanager.h>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <poll.h>
#include <unistd.h>
#include <sstream>
#include <vector>
#include <map>

static fcitx::Instance *instance = nullptr;
static fcitx::InputContext *latestFocusIn = nullptr;
static fcitx::InputContext *target = nullptr;
static fcitx::ICUUID boundUUID{};
static bool boundKnown = false;
static bool boundDestroyed = false;
static bool foreignFocus = false;
static std::map<fcitx::ICUUID, std::string> contextSenders;
static uint32_t roundNumber = 0;
static uint64_t sequence = 0;
static std::vector<std::string> buffered;

static void flushRecords()
{
    for (const auto &line : buffered) std::cout << line << '\n';
    buffered.clear();
    std::cout.flush();
}

static void record(const char *event, fcitx::InputContext *context = nullptr, bool captureSnapshot = false)
{
    auto *focused = captureSnapshot ? context : instance->inputContextManager().lastFocusedInputContext();
    auto *bound = boundKnown ? instance->inputContextManager().findByUUID(boundUUID) : nullptr;
    const bool sameEvent = boundKnown && context && context->uuid() == boundUUID;
    if (std::string(event) == "NATIVE_DESTROY" && sameEvent) boundDestroyed = true;
    if (std::string(event) == "NATIVE_FOCUS_IN" && boundKnown && !sameEvent) foreignFocus = true;
    const bool protectedBound = bound && bound->capabilityFlags().testAny(fcitx::CapabilityFlag::PasswordOrSensitive);
    const bool terminalBound = bound && bound->capabilityFlags().test(fcitx::CapabilityFlag::Terminal);
    const auto now = std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    std::ostringstream line;
    line << "{\"event\":\"" << event << "\",\"round\":" << roundNumber
              << ",\"sequence\":" << ++sequence << ",\"monotonic_us\":" << now
              << ",\"focused\":" << (focused ? "true" : "false")
              << ",\"target_known\":" << (target ? "true" : "false")
              << ",\"focused_target\":" << (target && focused == target ? "true" : "false")
              << ",\"same_as_event\":" << (focused && focused == context ? "true" : "false")
              << ",\"same_as_latest_in\":" << (focused && focused == latestFocusIn ? "true" : "false")
              << ",\"bound_known\":" << (boundKnown ? "true" : "false")
              << ",\"bound_alive\":" << (bound && !boundDestroyed ? "true" : "false")
              << ",\"event_same_bound\":" << (sameEvent ? "true" : "false")
              << ",\"focused_same_bound\":" << (boundKnown && focused && focused->uuid() == boundUUID ? "true" : "false")
              << ",\"bound_destroyed\":" << (boundDestroyed ? "true" : "false")
              << ",\"foreign_focus\":" << (foreignFocus ? "true" : "false")
              << ",\"bound_protected\":" << (protectedBound ? "true" : "false")
              << ",\"bound_terminal\":" << (terminalBound ? "true" : "false")
              << "}";
    if (buffered.size() >= 1000) std::abort();
    buffered.push_back(line.str());
}

void selectionNativeCaptureProbe(fcitx::InputContext *context)
{
    record("CAPTURE_READ", context, true);
}

class Control final : public fcitx::dbus::ObjectVTable<Control> {
public:
    Control(fcitx::Instance &engine, int gate)
        : engine_(engine), gate_(gate), connection_(fcitx::dbus::BusType::Session)
    {
        connection_.attachEventLoop(&engine_.eventLoop());
        if (!connection_.addObjectVTable("/probe", "org.example.SelectionFocusProbe", *this)
            || !connection_.requestName("org.example.SelectionFocusProbe", fcitx::dbus::RequestNameFlag::None))
            std::abort();
    }
    ~Control() { releaseSlot(); }
    void begin(uint32_t number)
    {
        roundNumber = number;
        boundKnown = boundDestroyed = foreignFocus = false;
        auto *context = engine_.inputContextManager().lastFocusedInputContext();
        if (context && context->hasFocus() && context->program() == "wps"
            && !context->capabilityFlags().testAny(fcitx::CapabilityFlag::PasswordOrSensitive)
            && !context->capabilityFlags().test(fcitx::CapabilityFlag::Terminal)) {
            boundUUID = context->uuid();
            boundKnown = true;
        }
        record("BEGIN", context);
    }
    void observe() { record("OBSERVE"); }
    std::string verify(uint32_t expectedPid)
    {
        auto *context = engine_.inputContextManager().lastFocusedInputContext();
        if (!context || !context->hasFocus()) return "NO_CONTEXT";
        const auto found = contextSenders.find(context->uuid());
        if (found == contextSenders.end()) return "SENDER_UNAVAILABLE";
        auto request = connection_.createMethodCall("org.freedesktop.DBus", "/org/freedesktop/DBus",
                                                  "org.freedesktop.DBus", "GetConnectionUnixProcessID");
        request << found->second;
        auto reply = request.call(100000);
        if (!reply || reply.isError()) return "PID_UNAVAILABLE";
        uint32_t actualPid = 0;
        reply >> actualPid;
        if (!reply || !actualPid || !expectedPid) return "PID_UNAVAILABLE";
        return actualPid == expectedPid ? "PID_MATCH" : "PID_MISMATCH";
    }
    void barrier() { record("BARRIER"); flushRecords(); }
    void gate()
    {
        record("GATE_ENTER");
        flushRecords();
        pollfd descriptor{gate_, POLLIN, 0};
        char release;
        if (poll(&descriptor, 1, 5000) != 1 || read(gate_, &release, 1) != 1) std::abort();
        record("GATE_RELEASE");
    }
    void quit() { flushRecords(); engine_.eventLoop().exit(); }
private:
    fcitx::Instance &engine_;
    int gate_;
    fcitx::dbus::Bus connection_;
    FCITX_OBJECT_VTABLE_METHOD(begin, "Begin", "u", "");
    FCITX_OBJECT_VTABLE_METHOD(verify, "Verify", "u", "s");
    FCITX_OBJECT_VTABLE_METHOD(observe, "Observe", "", "");
    FCITX_OBJECT_VTABLE_METHOD(barrier, "Barrier", "", "");
    FCITX_OBJECT_VTABLE_METHOD(gate, "Gate", "", "");
    FCITX_OBJECT_VTABLE_METHOD(quit, "Quit", "", "");
};

class NativeProbe final : public fcitx::AddonInstance {
public:
    explicit NativeProbe(fcitx::Instance &engine)
    {
        instance = &engine;
        const char *gate = std::getenv("AI_SELECTION_PROBE_GATE_FD");
        if (!gate || !std::getenv("DBUS_SESSION_BUS_ADDRESS")) std::abort();
        created_ = engine.watchEvent(fcitx::EventType::InputContextCreated, fcitx::EventWatcherPhase::Default,
            [](fcitx::Event &event) {
                auto *context = static_cast<fcitx::InputContextEvent &>(event).inputContext();
                if (context->program() == "wps") target = context;
                record("NATIVE_CREATE", context);
            });
        focusIn_ = engine.watchEvent(fcitx::EventType::InputContextFocusIn, fcitx::EventWatcherPhase::Default,
        [](fcitx::Event &event) {
            latestFocusIn = static_cast<fcitx::InputContextEvent &>(event).inputContext();
            auto *object = dynamic_cast<fcitx::dbus::ObjectVTableBase *>(latestFocusIn);
            auto *message = object ? object->currentMessage() : nullptr;
            if (message && message->interface() == "org.fcitx.Fcitx.InputContext1"
                && message->member() == "FocusIn" && !message->sender().empty()) contextSenders[latestFocusIn->uuid()] = message->sender();
            record("NATIVE_FOCUS_IN", latestFocusIn);
        });
        focusOut_ = engine.watchEvent(fcitx::EventType::InputContextFocusOut, fcitx::EventWatcherPhase::Default,
        [](fcitx::Event &event) {
            record("NATIVE_FOCUS_OUT", static_cast<fcitx::InputContextEvent &>(event).inputContext());
        });
        destroyed_ = engine.watchEvent(fcitx::EventType::InputContextDestroyed, fcitx::EventWatcherPhase::Default,
        [](fcitx::Event &event) {
            auto *context = static_cast<fcitx::InputContextEvent &>(event).inputContext();
            record("NATIVE_DESTROY", context);
            contextSenders.erase(context->uuid());
            if (latestFocusIn == context) latestFocusIn = nullptr;
            if (target == context) target = nullptr;
        });
        auto *module = engine.addonManager().addon("dbus", true);
        if (!module) std::abort();
        auto *connection = module->callWithSignature<fcitx::dbus::Bus *()>("DBusModule::bus");
        if (!connection || !connection->isOpen()) std::abort();
        bridge_ = std::make_unique<Selection::FcitxBridge>(&engine, *connection);
        control_ = std::make_unique<Control>(engine, std::atoi(gate));
        record("READY");
        flushRecords();
    }
private:
    std::unique_ptr<fcitx::HandlerTableEntry<fcitx::EventHandler>> created_, focusIn_, focusOut_, destroyed_;
    std::unique_ptr<Selection::FcitxBridge> bridge_;
    std::unique_ptr<Control> control_;
};

class ProbeFactory final : public fcitx::AddonFactory {
public:
    fcitx::AddonInstance *create(fcitx::AddonManager *manager) override
    {
        return new NativeProbe(*manager->instance());
    }
};
FCITX_ADDON_FACTORY(ProbeFactory)
