#pragma once
#include <QIcon>
#include <QString>

class QApplication;
class QWidget;
namespace Selection {
void configureHighDpi();
void skipTaskbarAndPager(QWidget *window);
QIcon applicationIcon();
QString interfaceLanguage(const QString &preference);
bool loadInterfaceTranslations(QApplication &application, const QString &preference);
QString skillLabel(const QString &skill);
}
