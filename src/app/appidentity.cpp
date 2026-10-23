#include "appidentity.h"
#include <QDirIterator>
#include <QFileInfo>
#include <QFile>
#include <QMap>
#include <QProcess>
#include <QStandardPaths>
#include <QTextStream>

namespace Selection {
static QMap<QString, QString> desktopEntry(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size() > 256 * 1024) return {};
    QTextStream stream(&file);
    QMap<QString, QString> result;
    bool active = false;
    while (!stream.atEnd()) {
        const auto line = stream.readLine().trimmed();
        if (line.startsWith('#') || line.isEmpty()) continue;
        if (line.startsWith('[')) { active = line == "[Desktop Entry]"; continue; }
        const auto separator = line.indexOf('=');
        if (active && separator > 0) result.insert(line.left(separator).trimmed(), line.mid(separator + 1));
    }
    return result;
}
QString applicationDisplayName(const QString &executable, const QString &language, const QStringList &dataLocations)
{
    const auto canonical = QFileInfo(executable).canonicalFilePath();
    int budget = 2048;
    const auto locations = dataLocations.isEmpty() ? QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation) : dataLocations;
    for (const auto &directory : locations) {
        QDirIterator entries(directory + "/applications", {"*.desktop"}, QDir::Files, QDirIterator::Subdirectories);
        while (entries.hasNext() && --budget >= 0) {
            const auto entry = desktopEntry(entries.next());
            const auto command = QProcess::splitCommand(entry.value("Exec"));
            if (command.isEmpty()) continue;
            const auto resolved = command.first().startsWith('/') ? command.first() : QStandardPaths::findExecutable(command.first());
            if (resolved.isEmpty() || canonical.isEmpty() || QFileInfo(resolved).canonicalFilePath() != canonical) continue;
            const auto name = entry.value("Name[" + language + "]", entry.value("Name[" + language.section('_', 0, 0) + "]", entry.value("Name")));
            if (!name.isEmpty()) return name;
        }
    }
    return QFileInfo(executable).fileName();
}
QString applicationDisplayText(const QString &name, const QString &executable)
{
    return (name.isEmpty() ? QFileInfo(executable).fileName() : name) + '\n' + executable;
}
}
