#include "agent.h"
#include "diagnostics/logging.h"
#include <QCoreApplication>
#include <QCommandLineParser>
#include <QFileInfo>
#include <sys/socket.h>
#include <sys/prctl.h>
#include <fcntl.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addOption({"log-level", "Diagnostics: off, error, info, debug", "level", "off"});
    parser.addOption({"ipc-fd", "Inherited private socket descriptor", "descriptor"});
    parser.addOption({"diagnostic-only", "No desktop registration or text access"});
    parser.addOption({"uos-compat-experiment", "Read-only PRIMARY experiment without accessibility privacy verification; no model or writeback"});
    parser.addOption({"selection-backend", "Mouse monitoring: x11 (XRecord) or dde", "backend", "x11"});
    parser.process(application);
    Selection::Log::setAgent(true);
    const auto backend = parser.value("selection-backend");
    if (backend != "x11" && backend != "dde") return 64;
    Selection::Log::Level logging;
    if (!Selection::Log::parseLevel(parser.value("log-level"), logging)) return 64;
    Selection::Log::setLevel(logging);
    Selection::Log::write(Selection::Log::Level::Info, "agent.start", {{"diagnostic", parser.isSet("diagnostic-only")}});
    bool valid = false;
    const int descriptor = parser.value("ipc-fd").toInt(&valid);
    int type = 0;
    socklen_t length = sizeof(type);
    if (!valid || descriptor < 3 || getsockopt(descriptor, SOL_SOCKET, SO_TYPE, &type, &length) != 0 || type != SOCK_STREAM) {
        Selection::Log::write(Selection::Log::Level::Error, "agent.start.failed", {{"code", "IPC_DESCRIPTOR_INVALID"}});
        return 64;
    }
    int domain = 0;
    length = sizeof(domain);
    struct ucred peer {};
    socklen_t peerLength = sizeof(peer);
    if (getsockopt(descriptor, SOL_SOCKET, SO_DOMAIN, &domain, &length) != 0 || domain != AF_UNIX
        || getsockopt(descriptor, SOL_SOCKET, SO_PEERCRED, &peer, &peerLength) != 0
        || peer.uid != getuid() || peer.pid != getppid() || fcntl(descriptor, F_SETFD, FD_CLOEXEC) != 0) {
        Selection::Log::write(Selection::Log::Level::Error, "agent.start.failed", {{"code", "IPC_PEER_INVALID"}}); return 64;
    }
    prctl(PR_SET_DUMPABLE, 0);
    Selection::Agent agent(descriptor, parser.isSet("diagnostic-only"), backend, nullptr, parser.isSet("uos-compat-experiment"));
    const auto result = application.exec();
    Selection::Log::write(Selection::Log::Level::Info, "agent.stop", {{"exit_code", result}});
    return result;
}
