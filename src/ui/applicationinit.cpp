#include "applicationinit.h"
#include <QApplication>
#include <QLibraryInfo>
#include <QLocale>
#include <QTranslator>

static void initializeTranslationResources()
{
    Q_INIT_RESOURCE(translations);
    Q_INIT_RESOURCE(application_icon);
}
namespace Selection {
void configureHighDpi()
{
    const auto value = qgetenv("QT_SCALE_FACTOR_ROUNDING_POLICY").toLower();
    if (value == "passthrough") QGuiApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
    else if (value == "round") QGuiApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::Round);
    else if (value == "ceil") QGuiApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::Ceil);
    else if (value == "floor") QGuiApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::Floor);
    else if (value == "roundpreferfloor") QGuiApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::RoundPreferFloor);
    qunsetenv("QT_SCALE_FACTOR_ROUNDING_POLICY");
}
QIcon applicationIcon()
{
    initializeTranslationResources();
    static const QIcon icon = [] {
        QIcon result;
        for (const auto size : {16, 24, 32, 48, 64, 128, 256, 512})
            result.addFile(QStringLiteral(":/icons/%1x%1/ai-selection.png").arg(size), QSize(size, size));
        return result;
    }();
    return icon;
}
QString interfaceLanguage(const QString &preference)
{
    if (preference == "zh_CN" || preference == "en_US") return preference;
    for (const auto &language : QLocale::system().uiLanguages()) {
        if (language.startsWith("zh", Qt::CaseInsensitive)) return "zh_CN";
        if (language.startsWith("en", Qt::CaseInsensitive)) return "en_US";
    }
    return "en_US";
}
bool loadInterfaceTranslations(QApplication &application, const QString &preference)
{
    initializeTranslationResources();
    const auto language = interfaceLanguage(preference);
    auto *qt = new QTranslator(&application);
    if (qt->load("qtbase_" + language, QLibraryInfo::path(QLibraryInfo::TranslationsPath))) application.installTranslator(qt);
    else delete qt;
    if (language == "zh_CN") return true;
    auto *translation = new QTranslator(&application);
    if (!translation->load(":/i18n/ai-selection_en_US.qm")) { delete translation; return false; }
    return application.installTranslator(translation);
}
QString skillLabel(const QString &skill)
{
    if (skill == "解释") return QCoreApplication::translate("Skills", "解释");
    if (skill == "翻译") return QCoreApplication::translate("Skills", "翻译");
    if (skill == "总结") return QCoreApplication::translate("Skills", "总结");
    if (skill == "扩写") return QCoreApplication::translate("Skills", "扩写");
    if (skill == "润色") return QCoreApplication::translate("Skills", "润色");
    if (skill == "问 AI") return QCoreApplication::translate("Skills", "问 AI");
    return skill;
}
}
