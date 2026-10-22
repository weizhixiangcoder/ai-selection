#include "selection-agent/accessibility.h"
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QJsonDocument>
#include <QTextStream>
#include <QTimer>

int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    QCommandLineParser parser;
    parser.addOptions({{"pid", "Synthetic fixture process", "pid"}, {"control", "Synthetic control name", "name"}});
    parser.process(application);
    bool valid = false;
    const auto pid = parser.value("pid").toLongLong(&valid);
    if (!valid || pid <= 0 || !parser.value("control").startsWith("safe-")) return 2;
    Selection::Accessibility accessibility;
    QObject::connect(&accessibility, &Selection::Accessibility::initialized, &application, [&](bool available) {
        if (!available) { application.exit(3); return; }
        accessibility.probe(pid, parser.value("control"));
    });
    QObject::connect(&accessibility, &Selection::Accessibility::captured, &application, [&](const QString &, const QJsonObject &result) {
        QTextStream(stdout) << QJsonDocument(result).toJson(QJsonDocument::Compact) << Qt::endl;
        application.exit(0);
    });
    QTimer::singleShot(8000, &application, [&] { application.exit(4); });
    accessibility.start();
    return application.exec();
}
