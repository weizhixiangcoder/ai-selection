#include "controller.h"
#include "startupdefaults.h"
#include "diagnostics/logging.h"
#include "ui/applicationinit.h"
#include <DApplication>
#include <QCommandLineParser>
#include <QDeadlineTimer>
#include <QDBusConnection>
#include <QDir>
#include <QLockFile>
#include <QStandardPaths>
#include <QSettings>
#include <QLocalServer>
#include <QLocalSocket>
#include <QTimer>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <cstdio>

int main(int argc, char **argv)
{
    umask(0077);
    Selection::configureHighDpi();
    Dtk::Widget::DApplication application(argc, argv);
    application.setApplicationName("ai-selection-dev");
    application.setOrganizationName("internal.ai-selection");
    application.setApplicationVersion(QStringLiteral(SELECTION_VERSION));
    application.setWindowIcon(Selection::applicationIcon());
    application.setDesktopFileName(QStringLiteral("ai-selection"));
    application.setQuitOnLastWindowClosed(false);
    QSettings settings("internal.ai-selection", "ai-selection-dev");
    const auto language = Selection::interfaceLanguage(settings.value("ui/language", "system").toString());
    application.loadTranslator({QLocale(language)});
    if (!Selection::loadInterfaceTranslations(application, language)) return 74;
    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOption({"log-level", "Application diagnostics: off, error, info, debug (default: off)", "level", "off"});
    parser.addOption({"debug", "Enable debug diagnostics (equivalent to --log-level debug)"});
    parser.addOption({"settings", "Open settings"});
    parser.addOption({"background", "Start in background with tray icon"});
    parser.addOption({"diagnostic-only", "Start without desktop monitoring"});
    parser.addOption({"uos-compat-experiment", "Read-only PRIMARY experiment without accessibility privacy verification; no model or writeback"});
    parser.addOption({"selection-backend", "Mouse monitoring: x11 (XRecord, default) or dde; restart required", "backend", "x11"});
    parser.addOption({"quit-after-ms", "Diagnostic smoke-test lifetime", "milliseconds"});
    parser.process(application);
    const auto backend = parser.value("selection-backend");
    if (backend != "x11" && backend != "dde") {
        std::fputs("Invalid selection backend: use x11 or dde.\n", stderr);
        return 64;
    }
    Selection::Log::Level logging = Selection::Log::Level::Off;
    if (!Selection::Log::parseLevel(parser.value("log-level"), logging)
        || (parser.isSet("debug") && parser.isSet("log-level"))) {
        std::fputs("Invalid logging options: use --log-level off|error|info|debug OR --debug.\n", stderr);
        return 64;
    }
    if (parser.isSet("debug")) logging = Selection::Log::Level::Debug;
    Selection::Log::setLevel(logging);
    const bool loggingSpecified = parser.isSet("debug") || parser.isSet("log-level");
    const bool diagnostic = parser.isSet("diagnostic-only");
    Selection::Log::write(Selection::Log::Level::Info, "app.start", {{"diagnostic", diagnostic}});
    if (!diagnostic && qEnvironmentVariable("XDG_SESSION_TYPE") != "x11") {
        Selection::Log::write(Selection::Log::Level::Error, "app.start.failed", {{"code", "X11_REQUIRED"}}); return 65;
    }
    auto runtime = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (runtime.isEmpty()) { Selection::Log::write(Selection::Log::Level::Error, "app.start.failed", {{"code", "RUNTIME_UNAVAILABLE"}}); return 66; }
    QLockFile lock(runtime + "/ai-selection-dev.lock");
    const QString activationPath = runtime + "/ai-selection-activation";
    if (!lock.tryLock(0)) {
        if (parser.isSet("selection-backend") || parser.isSet("uos-compat-experiment")) {
            std::fputs("Selection backend/experiment requires exiting the running instance before restart.\n", stderr);
            return 73;
        }
        QLocalSocket activation;
        activation.connectToServer(activationPath);
        if (!activation.waitForConnected(1500)) {
            Selection::Log::write(Selection::Log::Level::Error, "activation.failed", {{"code", "CONNECT_FAILED"}}); return 73;
        }
        const bool settingsRequested = parser.isSet("settings") || (!loggingSpecified && !parser.isSet("background"));
        const auto command = loggingSpecified ? "logging " + Selection::Log::levelName(logging).toUtf8()
            + (settingsRequested ? " settings\n" : "\n") : QByteArray(settingsRequested ? "settings\n" : "ensure-agent\n");
        if (activation.write(command) != command.size()
            || (activation.bytesToWrite() && !activation.waitForBytesWritten(1500))) {
            Selection::Log::write(Selection::Log::Level::Error, "activation.failed", {{"code", "WRITE_FAILED"}}); return 73;
        }
        if (loggingSpecified) {
            QDeadlineTimer acknowledgement(1500);
            while (!activation.canReadLine() && !acknowledgement.hasExpired()) {
                if (!activation.waitForReadyRead(int(acknowledgement.remainingTime()))) break;
            }
            if (!activation.canReadLine() || activation.readLine(16) != "OK\n") {
                Selection::Log::write(Selection::Log::Level::Error, "activation.failed", {{"code", "ACK_FAILED"}});
                std::fputs("Logging activation failed; retry after startup or restart with the installed application version.\n", stderr); return 73;
            }
            std::fputs("Log level updated in the running instance; output remains at its original stderr/journal.\n", stdout);
        }
        return 0;
    }
    QLocalServer activationServer;
    activationServer.setSocketOptions(QLocalServer::UserAccessOption);
    QLocalServer::removeServer(activationPath);
    if (!activationServer.listen(activationPath)) { Selection::Log::write(Selection::Log::Level::Error, "activation.failed", {{"code", "LISTEN_FAILED"}}); return 73; }
    prctl(PR_SET_DUMPABLE, 0);
    Selection::initializeStartupDefaults(settings, diagnostic, parser.isSet("uos-compat-experiment"));
    Selection::Controller controller(diagnostic, nullptr, backend, parser.isSet("uos-compat-experiment"));
    QObject::connect(&activationServer, &QLocalServer::newConnection, &controller, [&] {
        while (activationServer.hasPendingConnections()) {
            auto *connection = activationServer.nextPendingConnection();
            connection->setReadBufferSize(64);
            auto activate = [connection, &controller] {
                if (!connection->canReadLine()) return;
                const auto command = connection->readLine(64).trimmed();
                controller.ensureAgent();
                if (command == "settings") controller.showSettings();
                else if (command.startsWith("logging ")) {
                    const auto parts = command.split(char(32));
                    Selection::Log::Level requested;
                    if ((parts.size() == 2 || (parts.size() == 3 && parts.at(2) == "settings"))
                        && Selection::Log::parseLevel(QString::fromLatin1(parts.at(1)), requested)) {
                        controller.setLogLevel(requested);
                        if (parts.size() == 3) controller.showSettings();
                        connection->write("OK\n");
                    } else connection->write("ERROR\n");
                }
                connection->disconnectFromServer();
            };
            QObject::connect(connection, &QLocalSocket::readyRead, &controller, activate);
            QObject::connect(connection, &QLocalSocket::disconnected, connection, &QObject::deleteLater);
            QTimer::singleShot(1500, connection, [connection] { connection->abort(); connection->deleteLater(); });
            activate();
        }
    });
    if (!parser.isSet("background") || parser.isSet("settings")) controller.showSettings();
    bool valid = false;
    const int milliseconds = parser.value("quit-after-ms").toInt(&valid);
    if (diagnostic && valid && milliseconds > 0) QTimer::singleShot(milliseconds, &application, &QCoreApplication::quit);
    const auto result = application.exec();
    Selection::Log::write(Selection::Log::Level::Info, "app.stop", {{"exit_code", result}});
    return result;
}
