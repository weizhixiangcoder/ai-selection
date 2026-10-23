#pragma once
#include <QString>
#include <QStringList>

namespace Selection {
QString applicationDisplayName(const QString &executable, const QString &language, const QStringList &dataLocations = {});
QString applicationDisplayText(const QString &name, const QString &executable);
}
