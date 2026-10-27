#include "bridge.h"
#include <fcitx/addonfactory.h>
#include <fcitx/addonmanager.h>

namespace Selection {
class BridgeFactory final : public fcitx::AddonFactory {
public:
    fcitx::AddonInstance *create(fcitx::AddonManager *manager) override
    {
        try { return new FcitxBridge(manager->instance()); }
        catch (...) { return nullptr; }
    }
};
}
FCITX_ADDON_FACTORY(Selection::BridgeFactory)
