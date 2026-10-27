#include "selection-agent/x11gesture.h"
#include <QProcess>
#include <QtTest>

using namespace Selection;
class X11GestureTests : public QObject {
    Q_OBJECT
private slots:
    void escapeOnlyAndNoOrdinaryKeySignal()
    {
        QCOMPARE(qEnvironmentVariable("AI_SELECTION_SYNTHETIC_SESSION"), QString("1"));
        X11GestureSource source;
        QSignalSpy ready(&source, &X11GestureSource::monitorReady);
        QSignalSpy escapes(&source, &X11GestureSource::escapePressed);
        QSignalSpy presses(&source, &X11GestureSource::buttonPress);
        source.start();
        QTRY_VERIFY(!ready.isEmpty());
        QVERIFY(ready.first().first().toBool());
        QCOMPARE(QProcess::execute("xdotool", {"key", "a", "Return", "Escape"}), 0);
        QTRY_COMPARE(escapes.size(), 1);
        QCOMPARE(presses.size(), 0);
        source.stopMonitoring();
        QVERIFY(source.wait(2000));
        QCOMPARE(QProcess::execute("xdotool", {"key", "Escape"}), 0);
        QTest::qWait(50);
        QCOMPARE(escapes.size(), 1);
    }
    void lifecycleAndActualButtons()
    {
        QCOMPARE(qEnvironmentVariable("AI_SELECTION_SYNTHETIC_SESSION"), QString("1"));
        for (int repetition = 0; repetition < 5; ++repetition) {
            X11GestureSource source;
            QSignalSpy ready(&source, &X11GestureSource::monitorReady);
            QSignalSpy presses(&source, &X11GestureSource::buttonPress);
            QSignalSpy releases(&source, &X11GestureSource::buttonRelease);
            source.start();
            QTRY_VERIFY_WITH_TIMEOUT(!ready.isEmpty(), 3000);
            QVERIFY(ready.first().first().toBool());
            QCOMPARE(QProcess::execute("xdotool", {"mousemove", "310", "280", "click", "1"}), 0);
            QTRY_COMPARE_WITH_TIMEOUT(presses.size(), 1, 3000);
            QTRY_COMPARE_WITH_TIMEOUT(releases.size(), 1, 3000);
            QCOMPARE(presses.first().at(0).toInt(), 1);
            QCOMPARE(presses.first().at(1).toInt(), 310);
            QCOMPARE(presses.first().at(2).toInt(), 280);
            QVERIFY(presses.first().at(3).toUInt() > 0);
            QVERIFY(presses.first().at(4).toLongLong() > 0);
            source.stopMonitoring();
            QVERIFY(source.wait(2000));
            QCOMPARE(QProcess::execute("xdotool", {"click", "1"}), 0);
            QTest::qWait(80);
            QCOMPARE(presses.size(), 1);
            QCOMPARE(releases.size(), 1);
        }
    }
    void batchedButtons()
    {
        X11GestureSource source;
        QSignalSpy ready(&source, &X11GestureSource::monitorReady);
        QSignalSpy presses(&source, &X11GestureSource::buttonPress);
        QSignalSpy releases(&source, &X11GestureSource::buttonRelease);
        source.start();
        QTRY_VERIFY_WITH_TIMEOUT(!ready.isEmpty(), 3000);
        QVERIFY(ready.first().first().toBool());
        QCOMPARE(QProcess::execute("xdotool", {"click", "1", "click", "2", "click", "3", "click", "4"}), 0);
        QTRY_COMPARE_WITH_TIMEOUT(presses.size(), 4, 3000);
        QTRY_COMPARE_WITH_TIMEOUT(releases.size(), 4, 3000);
        for (int index = 0; index < 4; ++index) {
            QCOMPARE(presses.at(index).at(0).toInt(), index + 1);
            QCOMPARE(releases.at(index).at(0).toInt(), index + 1);
        }
        source.stopMonitoring();
        QVERIFY(source.wait(2000));
    }
    void unavailableDisplay()
    {
        const auto display = qgetenv("DISPLAY");
        qputenv("DISPLAY", ":65530");
        X11GestureSource source;
        QSignalSpy ready(&source, &X11GestureSource::monitorReady);
        source.start();
        const bool stopped = source.wait(3000);
        qputenv("DISPLAY", display);
        QVERIFY(stopped);
        QTRY_COMPARE(ready.size(), 1);
        QVERIFY(!ready.first().first().toBool());
    }
    void immediateStop()
    {
        for (int repetition = 0; repetition < 20; ++repetition) {
            X11GestureSource source;
            source.start();
            source.stopMonitoring();
            QVERIFY(source.wait(2000));
        }
    }
};
QTEST_GUILESS_MAIN(X11GestureTests)
#include "x11_gesture_tests.moc"
