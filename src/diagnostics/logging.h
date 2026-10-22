#pragma once
#include <QByteArray>
#include <QJsonObject>
#include <QString>

namespace Selection::Log {
enum class Level { Off, Error, Info, Debug };
bool parseLevel(const QString &name, Level &level);
QString levelName(Level level);
Level level();
void setLevel(Level level);
void setAgent(bool agent);
qint64 nextRequestId();
QByteArray encode(Level severity, const char *event, const QJsonObject &fields = {});
void write(Level severity, const char *event, const QJsonObject &fields = {});
}
