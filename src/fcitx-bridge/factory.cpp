#include "bridge.h"
#include <fcitx/addonfactory.h>
#include <fcitx/addonmanager.h>

namespace Selection {
class BridgeFactory final : public fcitx::AddonFactory {
public:
    fcitx::AddonInstance *create(fcitx::AddonManager *manager) override
    {
        try {
            auto *module = manager->addon("dbus", true);
            if (!module) return nullptr;
            auto *connection = module->callWithSignature<fcitx::dbus::Bus *()>("DBusModule::bus");
            if (!connection || !connection->isOpen()) return nullptr;
            return new FcitxBridge(manager->instance(), *connection);
        }
        catch (...) { return nullptr; }
    }
};
}
FCITX_ADDON_FACTORY(Selection::BridgeFactory)
