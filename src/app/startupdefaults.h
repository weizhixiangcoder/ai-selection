#pragma once
#include "modeldefaults.h"
#include <QSettings>

namespace Selection {
inline void initializeStartupDefaults(QSettings &settings, bool diagnosticOnly = false, bool compatibilityExperiment = false)
{
    if (diagnosticOnly || compatibilityExperiment) return;
    if (!settings.value("capture/defaultEnabledInitialized", false).toBool()) {
        settings.setValue("capture/enabled", true);
        settings.setValue("capture/defaultEnabledInitialized", true);
    }
    if (!settings.contains("ai/mode")) settings.setValue("ai/mode", DefaultModelMode);
    if (!settings.contains("cloud/endpoint")) settings.setValue("cloud/endpoint", DefaultCloudEndpoint);
    if (!settings.contains("cloud/model")) settings.setValue("cloud/model", DefaultCloudModel);
    settings.sync();
}
}
