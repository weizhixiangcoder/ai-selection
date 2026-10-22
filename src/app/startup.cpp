#include "startup.h"
#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QSaveFile>
#include <QStandardPaths>

namespace Selection {
static QString autostartPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + "/autostart/ai-selection.desktop";
}
bool autostartEnabled()
{
    if (!QFile::exists(autostartPath())) return true;
    QSettings entry(autostartPath(), QSettings::IniFormat);
    return !entry.value("Desktop Entry/Hidden", false).toBool();
}
bool setAutostartEnabled(bool enabled)
{
    if (!QDir().mkpath(QFileInfo(autostartPath()).absolutePath())) return false;
    QSaveFile file(autostartPath());
    if (!file.open(QIODevice::WriteOnly)) return false;
    const QByteArray entry = "[Desktop Entry]\nType=Application\nName=AI Selection\nName[zh_CN]=AI 划词\n"
        "Exec=ai-selection --background\nTryExec=ai-selection\nIcon=accessories-text-editor\nTerminal=false\n"
        "Hidden=" + QByteArray(enabled ? "false" : "true") + "\n";
    return file.write(entry) == entry.size() && file.commit();
}
}
