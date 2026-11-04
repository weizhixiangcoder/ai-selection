#pragma once
#include "modeldefaults.h"
#include <QFile>
#include <QString>
#include <QUrl>

namespace Selection {
inline QString bundledCloudKey()
{
    QFile resource(":/private-cloud/api-key");
    if (!resource.open(QIODevice::ReadOnly)) return {};
    const auto key = QString::fromUtf8(resource.read(4097)).trimmed();
    if (key.size() > 4096 || key.contains(QChar(10)) || key.contains(QChar(13)) || key.contains(QChar(0))) return {};
    return key;
}
inline QString resolveCloudKey(const QUrl &endpoint, const QString &userKey,
    const QString &bundledKey, bool bundledDisabled)
{
    if (!userKey.isEmpty()) return userKey;
    if (bundledDisabled || endpoint != QUrl(DefaultCloudEndpoint)) return {};
    return bundledKey;
}
}
