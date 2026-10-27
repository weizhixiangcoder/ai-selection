#include "selection-agent/accessibility.h"
#include "selection-agent/primaryselection.h"
#include "domain/contracts.h"
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QSocketNotifier>
#include <QTextStream>
#include <QTimer>
#include <memory>
#include <functional>
#include <fcntl.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    QCommandLineParser parser;
    parser.addOptions({{"pid", "Synthetic fixture process", "pid"}, {"control", "Synthetic control name", "name"},
        {"host-point", "Isolated synthetic-host hit-test coordinates", "x,y"},
        {"capture-fd", "Wait for synthetic gesture completion on an inherited pipe", "descriptor"},
        {"password-point", "Locate synthetic password geometry without reading text"},
        {"primary", "Wait for and verify a fresh synthetic PRIMARY selection"}});
    parser.process(application);
    bool valid = false;
    const auto pid = parser.value("pid").toLongLong(&valid);
    if (!valid || pid <= 0 || qEnvironmentVariable("AI_SELECTION_SYNTHETIC_SESSION") != "1"
        || (!parser.isSet("host-point") && !parser.isSet("password-point") && !parser.value("control").startsWith("safe-"))) return 2;
    int captureDescriptor = -1;
    if (parser.isSet("capture-fd")) {
        captureDescriptor = parser.value("capture-fd").toInt(&valid);
        if (!valid || captureDescriptor < 3 || fcntl(captureDescriptor, F_GETFD) < 0
            || !parser.isSet("primary") || !parser.isSet("host-point")) return 2;
    }
    std::unique_ptr<QSocketNotifier> captureNotifier;
    Selection::Accessibility accessibility;
    auto *connection = parser.isSet("primary") ? xcb_connect(nullptr, nullptr) : nullptr;
    const auto *screen = connection ? xcb_setup_roots_iterator(xcb_get_setup(connection)).data : nullptr;
    auto primary = screen ? std::make_unique<Selection::PrimarySelection>(connection, screen->root) : nullptr;
    QTimer events;
    if (primary) {
        QObject::connect(&events, &QTimer::timeout, &application, [&] {
            while (auto *event = xcb_poll_for_event(connection)) { primary->handle(event); free(event); }
        });
        events.start(10);
        primary->arm();
    }
    const auto since = Selection::Accessibility::monotonicMs();
    QElapsedTimer readiness;
    readiness.start();
    QElapsedTimer gestureReadiness;
    std::function<void()> pointCapture;
    QObject::connect(&accessibility, &Selection::Accessibility::initialized, &application, [&](bool available) {
        if (!available) { application.exit(3); return; }
        if (parser.isSet("password-point")) { accessibility.probe(pid, {}, true); return; }
        if (parser.isSet("host-point")) {
            const auto point = parser.value("host-point").split(',');
            if (point.size() != 2) { application.exit(2); return; }
            auto capture = [&, point] { accessibility.probePoint(pid, point.first().toInt(), point.last().toInt()); };
            pointCapture = capture;
            if (primary) {
                if (captureDescriptor >= 3) {
                    captureNotifier = std::make_unique<QSocketNotifier>(captureDescriptor, QSocketNotifier::Read);
                    QObject::connect(captureNotifier.get(), &QSocketNotifier::activated, &application, [&, capture] {
                        captureNotifier->setEnabled(false);
                        char trigger = 0;
                        const auto received = read(captureDescriptor, &trigger, 1);
                        close(captureDescriptor);
                        captureDescriptor = -1;
                        if (received != 1 || trigger != '1') { application.exit(2); return; }
                        gestureReadiness.start();
                        QTimer::singleShot(80, &application, capture);
                    });
                }
                QTextStream(stdout) << "READY" << Qt::endl;
                if (!captureNotifier) QTimer::singleShot(600, &application, capture);
            } else capture();
            return;
        }
        auto message = QDBusMessage::createMethodCall("internal.SelectionFixture", "/fixture", "internal.SelectionFixture", "SelectControl");
        message << parser.value("control");
        auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message), &application);
        QObject::connect(watcher, &QDBusPendingCallWatcher::finished, &application, [&, watcher] {
            watcher->deleteLater();
            QTimer::singleShot(100, &application, [&] { accessibility.probe(pid, parser.value("control"), parser.isSet("password-point")); });
        });
    });
    QObject::connect(&accessibility, &Selection::Accessibility::captured, &application, [&](const QString &, const QJsonObject &result) {
        const auto code = result.value("error").toString();
        const bool compatibility = primary && Selection::mayUsePrimaryCompatibility(code);
        if (parser.isSet("capture-fd") && gestureReadiness.isValid() && gestureReadiness.elapsed() < 1200
            && (code == "SELECTION_RANGE_UNSUPPORTED" || (compatibility && !primary->freshFor(pid, since)))) {
            QTimer::singleShot(80, &application, pointCapture);
            return;
        }
        if (!parser.isSet("host-point") && result.value("error") == "SELECT_UNAVAILABLE" && readiness.elapsed() < 2000) {
            QTimer::singleShot(100, &application, [&] { accessibility.probe(pid, parser.value("control"), parser.isSet("password-point")); });
            return;
        }
        if (primary && (result.value("primary_safe").toBool() || compatibility)) {
            if (primary->request(pid, since, [&, compatibility](const QString &text) {
                QTextStream(stdout) << QJsonDocument(QJsonObject{{"text", text}, {"capture_method", compatibility ? "primary-compat" : "primary"},
                    {"privacy_verified", !compatibility}}).toJson(QJsonDocument::Compact) << Qt::endl;
                application.exit(text.isEmpty() ? 5 : 0);
            })) return;
            if (parser.isSet("capture-fd") && gestureReadiness.isValid() && gestureReadiness.elapsed() < 1200) {
                QTimer::singleShot(80, &application, pointCapture);
                return;
            }
            application.exit(5);
            return;
        }
        QTextStream(stdout) << QJsonDocument(result).toJson(QJsonDocument::Compact) << Qt::endl;
        application.exit(0);
    });
    QTimer::singleShot(8000, &application, [&] { application.exit(4); });
    accessibility.start();
    const auto result = application.exec();
    if (captureDescriptor >= 3) close(captureDescriptor);
    primary.reset();
    if (connection) xcb_disconnect(connection);
    return result;
}
