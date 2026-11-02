#pragma once
#include <QIcon>
#include <QString>

class QApplication;
namespace Selection {
void configureHighDpi();
QIcon applicationIcon();
QString interfaceLanguage(const QString &preference);
bool loadInterfaceTranslations(QApplication &application, const QString &preference);
QString skillLabel(const QString &skill);
}
