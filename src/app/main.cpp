#include "controller.h"
#include <DApplication>
#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDir>
#include <QLockFile>
#include <QStandardPaths>
#include <QTimer>
#include <sys/prctl.h>
#include <sys/stat.h>

int main(int argc, char **argv)
{
    umask(0077);
    Dtk::Widget::DApplication application(argc, argv);
    application.setApplicationName("ai-selection-dev");
    application.setOrganizationName("internal.ai-selection");
    application.setApplicationVersion("0.1.0");
    application.setQuitOnLastWindowClosed(false);
    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOption({"settings", "Open settings"});
    parser.addOption({"diagnostic-only", "Start without desktop monitoring"});
    parser.addOption({"quit-after-ms", "Diagnostic smoke-test lifetime", "milliseconds"});
    parser.process(application);
    const bool diagnostic = parser.isSet("diagnostic-only");
    if (!diagnostic && qEnvironmentVariable("XDG_SESSION_TYPE") != "x11") return 65;
    auto runtime = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (runtime.isEmpty()) return 66;
    QLockFile lock(runtime + "/ai-selection-dev.lock");
    if (!lock.tryLock(0)) return 73;
    prctl(PR_SET_DUMPABLE, 0);
    Selection::Controller controller(diagnostic);
    controller.showSettings();
    bool valid = false;
    const int milliseconds = parser.value("quit-after-ms").toInt(&valid);
    if (diagnostic && valid && milliseconds > 0) QTimer::singleShot(milliseconds, &application, &QCoreApplication::quit);
    return application.exec();
}
