#include "agent.h"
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
    parser.addOption({"ipc-fd", "Inherited private socket descriptor", "descriptor"});
    parser.addOption({"diagnostic-only", "No desktop registration or text access"});
    parser.process(application);
    bool valid = false;
    const int descriptor = parser.value("ipc-fd").toInt(&valid);
    int type = 0;
    socklen_t length = sizeof(type);
    if (!valid || descriptor < 3 || getsockopt(descriptor, SOL_SOCKET, SO_TYPE, &type, &length) != 0 || type != SOCK_STREAM)
        return 64;
    int domain = 0;
    length = sizeof(domain);
    struct ucred peer {};
    socklen_t peerLength = sizeof(peer);
    if (getsockopt(descriptor, SOL_SOCKET, SO_DOMAIN, &domain, &length) != 0 || domain != AF_UNIX
        || getsockopt(descriptor, SOL_SOCKET, SO_PEERCRED, &peer, &peerLength) != 0
        || peer.uid != getuid() || peer.pid != getppid() || fcntl(descriptor, F_SETFD, FD_CLOEXEC) != 0) return 64;
    prctl(PR_SET_DUMPABLE, 0);
    Selection::Agent agent(descriptor, parser.isSet("diagnostic-only"));
    return application.exec();
}
