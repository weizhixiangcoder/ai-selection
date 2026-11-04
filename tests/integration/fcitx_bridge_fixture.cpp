#include "fcitx-bridge/bridge.h"
#include <fcitx/inputcontextmanager.h>
#include <fcitx/surroundingtext.h>
#include <fcitx-utils/capabilityflags.h>
#include <fcitx-utils/utf8.h>
#include <iostream>
#include <unistd.h>

class SyntheticContext final : public fcitx::InputContext {
public:
    explicit SyntheticContext(fcitx::InputContextManager &manager)
        : InputContext(manager, "synthetic-editor") { created(); }
    ~SyntheticContext() override { destroy(); }
    const char *frontend() const override { return "synthetic"; }
    std::string committed;
    unsigned int commits = 0;
    bool dropReply = false;
private:
    void commitStringImpl(const std::string &text) override
    {
        committed = text;
        ++commits;
        if (dropReply) _exit(0);
    }
    void deleteSurroundingTextImpl(int, unsigned int) override { std::abort(); }
    void forwardKeyImpl(const fcitx::ForwardKeyEvent &) override { std::abort(); }
    void updatePreeditImpl() override {}
};
class Fixture final : public fcitx::dbus::ObjectVTable<Fixture> {
public:
    Fixture(fcitx::Instance &instance, fcitx::dbus::Bus &connection)
        : instance_(instance), context_(instance.inputContextManager()), other_(instance.inputContextManager()),
          connection_(connection)
    {
        connection_.attachEventLoop(&instance.eventLoop());
        connection_.addObjectVTable("/fixture", "org.deepin.AISelection.BridgeFixture", *this);
        connection_.requestName("org.deepin.AISelection.BridgeFixture", fcitx::dbus::RequestNameFlag::None);
        reset();
        startBridge();
    }
    ~Fixture() { releaseSlot(); }
    void reset()
    {
        other_.focusOut();
        context_.setCapabilityFlags(fcitx::CapabilityFlag::SurroundingText);
        context_.surroundingText().setText("  原文🙂  ", 7, 0);
        context_.focusIn();
        context_.committed.clear();
        context_.commits = 0;
        other_.committed.clear();
        other_.commits = 0;
    }
    void change(const std::string &text, bool surrounding)
    {
        if (surrounding) context_.surroundingText().setText(text, fcitx::utf8::length(text), 0);
        else context_.surroundingText().invalidate();
    }
    void focus(bool original)
    {
        if (original) { other_.focusOut(); context_.focusIn(); }
        else { context_.focusOut(); other_.focusIn(); }
    }
    void protect(uint32_t kind)
    {
        context_.setCapabilityFlags(kind == 1 ? fcitx::CapabilityFlag::Password
            : kind == 2 ? fcitx::CapabilityFlag::Terminal : fcitx::CapabilityFlag::Sensitive);
    }
    void blur() { context_.focusOut(); other_.focusOut(); }
    std::string output() { return context_.committed; }
    uint32_t count() { return context_.commits; }
    std::string otherOutput() { return other_.committed; }
    uint32_t otherCount() { return other_.commits; }
    std::string callerlessCurrent() { return bridge_->commitCurrent("selection", "synthetic-editor", "output"); }
    void quit() { instance_.eventLoop().exit(); }
    void dropReply() { context_.dropReply = true; }
    void moveCursor() { context_.surroundingText().setCursor(0, 7); }
    void stopBridge() { bridge_.reset(); }
    void startBridge() { if (!bridge_) bridge_ = std::make_unique<Selection::FcitxBridge>(&instance_, connection_); }
private:
    fcitx::Instance &instance_;
    SyntheticContext context_;
    SyntheticContext other_;
    fcitx::dbus::Bus &connection_;
    std::unique_ptr<Selection::FcitxBridge> bridge_;
    FCITX_OBJECT_VTABLE_METHOD(reset, "Reset", "", "");
    FCITX_OBJECT_VTABLE_METHOD(change, "Change", "sb", "");
    FCITX_OBJECT_VTABLE_METHOD(focus, "Focus", "b", "");
    FCITX_OBJECT_VTABLE_METHOD(protect, "Protect", "u", "");
    FCITX_OBJECT_VTABLE_METHOD(blur, "Blur", "", "");
    FCITX_OBJECT_VTABLE_METHOD(output, "Output", "", "s");
    FCITX_OBJECT_VTABLE_METHOD(count, "Count", "", "u");
    FCITX_OBJECT_VTABLE_METHOD(otherOutput, "OtherOutput", "", "s");
    FCITX_OBJECT_VTABLE_METHOD(otherCount, "OtherCount", "", "u");
    FCITX_OBJECT_VTABLE_METHOD(callerlessCurrent, "CallerlessCurrent", "", "s");
    FCITX_OBJECT_VTABLE_METHOD(quit, "Quit", "", "");
    FCITX_OBJECT_VTABLE_METHOD(dropReply, "DropReply", "", "");
    FCITX_OBJECT_VTABLE_METHOD(moveCursor, "MoveCursor", "", "");
    FCITX_OBJECT_VTABLE_METHOD(stopBridge, "StopBridge", "", "");
    FCITX_OBJECT_VTABLE_METHOD(startBridge, "StartBridge", "", "");
};
int main(int argc, char **argv)
{
    fcitx::Instance instance(argc, argv);
    instance.initialize();
    fcitx::dbus::Bus connection(fcitx::dbus::BusType::Session);
    connection.attachEventLoop(&instance.eventLoop());
    Fixture fixture(instance, connection);
    std::cout << "READY" << std::endl;
    instance.eventLoop().exec();
}
