#include "selection-agent/accessibility.h"
#include "selection-agent/primaryselection.h"
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QTextStream>
#include <QTimer>
#include <memory>

int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    QCommandLineParser parser;
    parser.addOptions({{"pid", "Synthetic fixture process", "pid"}, {"control", "Synthetic control name", "name"},
        {"host-point", "Isolated synthetic-host hit-test coordinates", "x,y"},
        {"primary", "Wait for and verify a fresh synthetic PRIMARY selection"}});
    parser.process(application);
    bool valid = false;
    const auto pid = parser.value("pid").toLongLong(&valid);
    if (!valid || pid <= 0 || qEnvironmentVariable("AI_SELECTION_SYNTHETIC_SESSION") != "1"
        || (!parser.isSet("host-point") && !parser.value("control").startsWith("safe-"))) return 2;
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
    QObject::connect(&accessibility, &Selection::Accessibility::initialized, &application, [&](bool available) {
        if (!available) { application.exit(3); return; }
        if (parser.isSet("host-point")) {
            const auto point = parser.value("host-point").split(',');
            if (point.size() != 2) { application.exit(2); return; }
            auto capture = [&, point] { accessibility.probePoint(pid, point.first().toInt(), point.last().toInt()); };
            if (primary) {
                QTextStream(stdout) << "READY" << Qt::endl;
                QTimer::singleShot(600, &application, capture);
            } else capture();
            return;
        }
        auto message = QDBusMessage::createMethodCall("internal.SelectionFixture", "/fixture", "internal.SelectionFixture", "SelectControl");
        message << parser.value("control");
        auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message), &application);
        QObject::connect(watcher, &QDBusPendingCallWatcher::finished, &application, [&, watcher] {
            watcher->deleteLater();
            QTimer::singleShot(100, &application, [&] { accessibility.probe(pid, parser.value("control")); });
        });
    });
    QObject::connect(&accessibility, &Selection::Accessibility::captured, &application, [&](const QString &, const QJsonObject &result) {
        if (!parser.isSet("host-point") && result.value("error") == "SELECT_UNAVAILABLE" && readiness.elapsed() < 2000) {
            QTimer::singleShot(100, &application, [&] { accessibility.probe(pid, parser.value("control")); });
            return;
        }
        if (primary && result.value("primary_safe").toBool()) {
            if (primary->request(pid, since, [&](const QString &text) {
                QTextStream(stdout) << QJsonDocument(QJsonObject{{"text", text}, {"capture_method", "primary"}}).toJson(QJsonDocument::Compact) << Qt::endl;
                application.exit(text.isEmpty() ? 5 : 0);
            })) return;
            application.exit(5);
            return;
        }
        QTextStream(stdout) << QJsonDocument(result).toJson(QJsonDocument::Compact) << Qt::endl;
        application.exit(0);
    });
    QTimer::singleShot(8000, &application, [&] { application.exit(4); });
    accessibility.start();
    const auto result = application.exec();
    primary.reset();
    if (connection) xcb_disconnect(connection);
    return result;
}
