#include "selection-agent/fcitxwriter.h"
#include <QApplication>
#include <QClipboard>
#include <QFileInfo>
#include <QInputMethod>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusReply>
#include <QLineEdit>
#include <QProcess>
#include <QVBoxLayout>
#include <QTest>

using namespace Selection;
class FcitxHostTests final : public QObject {
    Q_OBJECT
private slots:
    void actualFcitxQtCommit()
    {
        QVERIFY(qEnvironmentVariable("AI_SELECTION_SYNTHETIC_SESSION") == "1");
        QVERIFY(qEnvironmentVariable("QT_IM_MODULE") == "fcitx");
        auto *bus = QDBusConnection::sessionBus().interface();
        const QDBusReply<QString> bridgeOwner = bus->serviceOwner("org.deepin.AISelection.FcitxBridge1");
        const QDBusReply<QString> frontendOwner = bus->serviceOwner("org.fcitx.Fcitx5");
        QVERIFY(bridgeOwner.isValid() && frontendOwner.isValid());
        QCOMPARE(bridgeOwner.value(), frontendOwner.value());
        QWidget host;
        auto *layout = new QVBoxLayout(&host);
        QLineEdit edit;
        layout->addWidget(&edit);
        const QString original = QStringLiteral("Original 中文🙂");
        edit.setText(original);
        host.show();
        host.activateWindow();
        QCOMPARE(QProcess::execute("xdotool", {"windowfocus", QString::number(host.winId())}), 0);
        edit.setFocus();
        edit.selectAll();
        QGuiApplication::inputMethod()->update(Qt::ImQueryAll);
        QTest::qWait(1000);
        FcitxWriter writer;
        bool done = false;
        bool available = false;
        writer.capture(original, QFileInfo(QCoreApplication::applicationFilePath()).fileName(), [&](bool value) {
            available = value;
            done = true;
        });
        QTRY_VERIFY(done);
        QVERIFY2(available, "Real Fcitx5 did not expose a matching Qt input context");
        QWidget resultWindow;
        auto *resultLayout = new QVBoxLayout(&resultWindow);
        QLineEdit otherInput;
        resultLayout->addWidget(&otherInput);
        resultWindow.show();
        QCOMPARE(QProcess::execute("xdotool", {"windowfocus", QString::number(resultWindow.winId())}), 0);
        otherInput.setFocus();
        QTest::qWait(250);
        QString status;
        writer.check([&](const QString &value) { status = value; });
        QTRY_COMPARE(status, "TARGET_NOT_FOCUSED");
        QCOMPARE(QProcess::execute("xdotool", {"windowfocus", QString::number(host.winId())}), 0);
        edit.setFocus();
        QTest::qWait(250);
        writer.check([&](const QString &value) { status = value; });
        QTRY_COMPARE(status, "READY");
        QApplication::clipboard()->setText("synthetic-clipboard-sentinel");
        const QString output = QStringLiteral("  Replacement 中文🙂  ");
        writer.commit(output, [&](const QString &value) { status = value; });
        QTRY_COMPARE(status, "COMMIT_SENT");
        QTRY_COMPARE(edit.text(), output);
        QVERIFY(otherInput.text().isEmpty());
        QCOMPARE(QApplication::clipboard()->text(), "synthetic-clipboard-sentinel");
        writer.commit("must-not-appear", [&](const QString &value) { status = value; });
        QCOMPARE(status, "LEASE_INVALID");
        QCOMPARE(edit.text(), output);
        edit.undo();
        QCOMPARE(edit.text(), original);
        edit.setEchoMode(QLineEdit::Password);
        edit.selectAll();
        QGuiApplication::inputMethod()->update(Qt::ImQueryAll);
        QTest::qWait(250);
        done = false;
        writer.capture(original, QFileInfo(QCoreApplication::applicationFilePath()).fileName(), [&](bool value) {
            available = value;
            done = true;
        });
        QTRY_VERIFY(done);
        QVERIFY(!available);
    }
};
int main(int argc, char **argv)
{
    qunsetenv("QT_SCALE_FACTOR_ROUNDING_POLICY");
    QApplication application(argc, argv);
    FcitxHostTests tests;
    return QTest::qExec(&tests, argc, argv);
}
#include "fcitx_host_tests.moc"
