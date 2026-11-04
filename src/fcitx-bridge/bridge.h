#pragma once
#include <fcitx/addoninstance.h>
#include <fcitx/inputcontext.h>
#include <fcitx/instance.h>
#include <fcitx-utils/dbus/bus.h>
#include <chrono>
#include <map>

namespace Selection {
class FcitxBridge final : public fcitx::AddonInstance, public fcitx::dbus::ObjectVTable<FcitxBridge> {
public:
    FcitxBridge(fcitx::Instance *instance, fcitx::dbus::Bus &connection);
    ~FcitxBridge() override;
    std::string capture(const std::string &selection, const std::string &program);
    std::string commitCurrent(const std::string &selection, const std::string &program, const std::string &text);
    std::string check(const std::string &token);
    std::string commit(const std::string &token, const std::string &text);
    void cancel(const std::string &token);
private:
    struct Lease {
        fcitx::ICUUID context;
        std::string caller;
        std::string selection;
        bool surroundingVerified = false;
        unsigned int cursor = 0;
        unsigned int anchor = 0;
        std::chrono::steady_clock::time_point deadline;
    };
    std::string caller() const;
    std::string validate(const Lease &lease) const;
    void expire();
    fcitx::Instance *instance_;
    fcitx::dbus::Bus &connection_;
    bool nameRequested_ = false;
    std::map<std::string, Lease> leases_;
    std::unique_ptr<fcitx::EventSourceTime> cleanup_;
    FCITX_OBJECT_VTABLE_METHOD(capture, "Capture", "ss", "s");
    FCITX_OBJECT_VTABLE_METHOD(commitCurrent, "CommitCurrent", "sss", "s");
    FCITX_OBJECT_VTABLE_METHOD(check, "Check", "s", "s");
    FCITX_OBJECT_VTABLE_METHOD(commit, "Commit", "ss", "s");
    FCITX_OBJECT_VTABLE_METHOD(cancel, "Cancel", "s", "");
};
}
