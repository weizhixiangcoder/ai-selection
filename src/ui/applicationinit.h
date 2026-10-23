#pragma once
#include <QString>

class QApplication;
namespace Selection {
void configureHighDpi();
QString interfaceLanguage(const QString &preference);
bool loadInterfaceTranslations(QApplication &application, const QString &preference);
QString skillLabel(const QString &skill);
}
