#include "applicationinit.h"
#include <QApplication>
#include <DPlatformWindowHandle>
#include <QLibrary>
#include <QLibraryInfo>
#include <QLocale>
#include <QTranslator>
#include <QWidget>
#include <QtGui/qguiapplication_platform.h>
#include <X11/Xlib.h>

static void initializeTranslationResources()
{
    Q_INIT_RESOURCE(translations);
    Q_INIT_RESOURCE(application_icon);
}
namespace Selection {
void skipTaskbarAndPager(QWidget *window)
{
    if (!qGuiApp->platformName().contains("xcb")) return;
    auto *native = qGuiApp->nativeInterface<QNativeInterface::QX11Application>();
    if (!native || !native->display()) return;
    static QLibrary x11(QStringLiteral("X11"), 6);
    static const auto internAtom = reinterpret_cast<decltype(&XInternAtom)>(x11.resolve("XInternAtom"));
    static const auto getAttributes = reinterpret_cast<decltype(&XGetWindowAttributes)>(x11.resolve("XGetWindowAttributes"));
    static const auto getProperty = reinterpret_cast<decltype(&XGetWindowProperty)>(x11.resolve("XGetWindowProperty"));
    static const auto changeProperty = reinterpret_cast<decltype(&XChangeProperty)>(x11.resolve("XChangeProperty"));
    static const auto freeData = reinterpret_cast<decltype(&XFree)>(x11.resolve("XFree"));
    static const auto sendEvent = reinterpret_cast<decltype(&XSendEvent)>(x11.resolve("XSendEvent"));
    static const auto flush = reinterpret_cast<decltype(&XFlush)>(x11.resolve("XFlush"));
    if (!internAtom || !getAttributes || !getProperty || !changeProperty || !freeData || !sendEvent || !flush) return;
    auto *display = native->display();
    auto id = window->winId();
    if (auto *handle = window->findChild<Dtk::Widget::DPlatformWindowHandle *>()) {
        if (const auto realId = handle->realWindowId()) id = realId;
    }
    XWindowAttributes attributes{};
    if (!getAttributes(display, id, &attributes)) return;
    const auto stateAtom = internAtom(display, "_NET_WM_STATE", False);
    const auto taskbarAtom = internAtom(display, "_NET_WM_STATE_SKIP_TASKBAR", False);
    const auto pagerAtom = internAtom(display, "_NET_WM_STATE_SKIP_PAGER", False);
    if (attributes.map_state == IsUnmapped) {
        const auto atomType = internAtom(display, "ATOM", False);
        Atom actualType = None;
        int format = 0;
        unsigned long count = 0;
        unsigned long remaining = 0;
        unsigned char *data = nullptr;
        const auto result = getProperty(display, id, stateAtom, 0, 1024, False, atomType,
            &actualType, &format, &count, &remaining, &data);
        QList<unsigned long> states;
        if (result == Success && actualType == atomType && format == 32) {
            const auto *atoms = reinterpret_cast<unsigned long *>(data);
            for (unsigned long index = 0; index < count; ++index) states.append(atoms[index]);
        }
        if (data) freeData(data);
        if (!states.contains(taskbarAtom)) states.append(taskbarAtom);
        if (!states.contains(pagerAtom)) states.append(pagerAtom);
        changeProperty(display, id, stateAtom, atomType, 32, PropModeReplace,
            reinterpret_cast<const unsigned char *>(states.constData()), int(states.size()));
    }
    XEvent event{};
    event.xclient.type = ClientMessage;
    event.xclient.display = display;
    event.xclient.window = id;
    event.xclient.message_type = stateAtom;
    event.xclient.format = 32;
    event.xclient.data.l[0] = 1;
    event.xclient.data.l[1] = taskbarAtom;
    event.xclient.data.l[2] = pagerAtom;
    event.xclient.data.l[3] = 1;
    sendEvent(display, attributes.root, False, SubstructureRedirectMask | SubstructureNotifyMask, &event);
    flush(display);
}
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
