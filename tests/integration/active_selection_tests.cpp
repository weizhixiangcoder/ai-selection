#include "selection-agent/accessibility.h"
#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusReply>
#include <QUuid>
#include <QtTest>

using namespace Selection;
class ActiveSelectionTests : public QObject {
    Q_OBJECT
private:
    Accessibility accessibility_;
    qint64 pid_ = 0;
    QString candidate_;
    qint64 since_ = 0;
    QDBusMessage call(const QString &method, const QVariantList &arguments = {})
    {
        auto message = QDBusMessage::createMethodCall("internal.SelectionFixture", "/fixture", "internal.SelectionFixture", method);
        message.setArguments(arguments);
        return QDBusConnection::sessionBus().call(message);
    }
    QPoint point(const QString &control)
    {
        const auto reply = call("ControlPoint", {control});
        if (reply.type() == QDBusMessage::ErrorMessage || reply.arguments().isEmpty()) return {-1, -1};
        const auto coordinates = qdbus_cast<QVariantMap>(reply.arguments().first());
        return {coordinates.value("x", -1).toInt(), coordinates.value("y", -1).toInt()};
    }
    void prepare(const QString &control, bool expected = true)
    {
        candidate_ = QUuid::createUuid().toString();
        since_ = Accessibility::monotonicMs();
        const auto coordinates = point(control);
        QVERIFY(coordinates.x() >= 0 && coordinates.y() >= 0);
        QSignalSpy prepared(&accessibility_, &Accessibility::baselinePrepared);
        accessibility_.beginCapture(pid_, since_, candidate_, coordinates.x(), coordinates.y());
        QVERIFY(prepared.wait(4000));
        QCOMPARE(prepared.first().at(0).toString(), candidate_);
        QCOMPARE(prepared.first().at(1).toBool(), expected);
    }
    QJsonObject capture(const QString &control, const QString &candidate = {})
    {
        const auto coordinates = point(control);
        QSignalSpy captured(&accessibility_, &Accessibility::captured);
        accessibility_.capture(pid_, since_, candidate.isEmpty() ? candidate_ : candidate, coordinates.x(), coordinates.y(), false);
        if (!captured.wait(4000)) return {{"error", "TEST_TIMEOUT"}};
        return captured.first().at(1).toJsonObject();
    }
private slots:
    void initTestCase()
    {
        QCOMPARE(qEnvironmentVariable("AI_SELECTION_SYNTHETIC_SESSION"), "1");
        const QDBusReply<uint> reply = QDBusConnection::sessionBus().interface()->servicePid("internal.SelectionFixture");
        QVERIFY(reply.isValid());
        pid_ = reply.value();
        QSignalSpy initialized(&accessibility_, &Accessibility::initialized);
        accessibility_.start();
        QVERIFY(initialized.wait(4000));
        QVERIFY(initialized.first().first().toBool());
        accessibility_.setEnabled(true);
        accessibility_.suppressSelectionEvents();
    }
    void init()
    {
        accessibility_.cancelCapture();
        QVERIFY(call("ClearSelections").type() != QDBusMessage::ErrorMessage);
    }
    void changedSelectionWithoutEventOrPrimary()
    {
        prepare("safe-editable");
        call("SelectControl", {"safe-editable"});
        const auto result = capture("safe-editable");
        QCOMPARE(result.value("text").toString(), QStringLiteral("  SAFE 中文🙂 tail  "));
        QCOMPARE(result.value("capture_method").toString(), "atspi");
        QCOMPARE(result.value("write_capability").toString(), "unsupported");
    }
    void changedNonemptyRange()
    {
        call("SelectControl", {"safe-readonly"});
        prepare("safe-readonly");
        call("SelectRange", {"safe-readonly", 2, 4});
        QCOMPARE(capture("safe-readonly").value("text").toString(), "FE_R");
    }
    void overlongSelectionsReturnContentFreeReason()
    {
        for (int characters : {20001, 40001}) {
            prepare("safe-editable");
            call("SetSelectionLength", {characters});
            const auto result = capture("safe-editable");
            QCOMPARE(result.value("error").toString(), "SELECTION_TOO_LONG");
            QVERIFY(!result.contains("text"));
            call("SetSelectionLength", {0});
        }
    }
    void unchangedOldSelectionRejected()
    {
        call("SelectControl", {"safe-editable"});
        prepare("safe-editable");
        const auto result = capture("safe-editable");
        QCOMPARE(result.value("error").toString(), "SELECTION_NOT_FRESH");
        QVERIFY(!result.contains("text"));
    }
    void otherControlRejected()
    {
        prepare("safe-editable");
        call("SelectControl", {"safe-readonly"});
        const auto result = capture("safe-readonly");
        QCOMPARE(result.value("error").toString(), "SELECTION_NOT_FRESH");
        QVERIFY(!result.contains("text"));
    }
    void cancelledAndWrongCandidateRejected()
    {
        prepare("safe-editable");
        call("SelectControl", {"safe-editable"});
        QCOMPARE(capture("safe-editable", "other-candidate").value("error").toString(), "SELECTION_NOT_FRESH");
        accessibility_.cancelCapture();
        QCOMPARE(capture("safe-editable").value("error").toString(), "SELECTION_NOT_FRESH");
    }
    void passwordRejected()
    {
        prepare("safe-password", false);
        call("SelectControl", {"safe-password"});
        const auto result = capture("safe-password");
        QVERIFY(!result.contains("text"));
    }
    void originalPressAndEnableRequired()
    {
        prepare("safe-editable");
        call("SelectControl", {"safe-editable"});
        ++since_;
        QCOMPARE(capture("safe-editable").value("error").toString(), "SELECTION_NOT_FRESH");
        --since_;
        accessibility_.setEnabled(false);
        const auto result = capture("safe-editable");
        QVERIFY(!result.contains("text"));
        accessibility_.setEnabled(true);
    }
};
QTEST_GUILESS_MAIN(ActiveSelectionTests)
#include "active_selection_tests.moc"
