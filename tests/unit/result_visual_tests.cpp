#include "ui/resultpanel.h"
#include "ui/applicationinit.h"
#include <DMainWindow>
#include <DTitlebar>
#include <QApplication>
#include <QBoxLayout>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QTextBlock>
#include <QToolButton>
#include <QTranslator>
#include <QtTest>

using namespace Selection;
class ResultVisualTests : public QObject {
    Q_OBJECT
private slots:
    void baselineAndIntegratedHeader()
    {
        ResultPanel panel(QStringLiteral("翻译"), "Synthetic selection");
        panel.show();
        QTest::qWait(20);
        QCOMPARE(panel.width(), 420);
        auto *window = qobject_cast<Dtk::Widget::DMainWindow *>(&panel);
        QVERIFY2(window, "Use a recoverable DTK window with a single integrated title area");
        QVERIFY(panel.windowFlags().testFlag(Qt::WindowMinimizeButtonHint));
        QVERIFY(!panel.windowFlags().testFlag(Qt::Tool));
        auto *heading = panel.findChild<QLabel *>("resultHeading");
        QVERIFY(heading);
        QCOMPARE(heading->text(), skillLabel(QStringLiteral("翻译")));
        QVERIFY(window->titlebar()->isAncestorOf(panel.findChild<QComboBox *>("resultSkill")));
    }
    void translationUsesTwoRealParameterColumns()
    {
        ResultPanel panel(QStringLiteral("翻译"), "Synthetic selection");
        panel.show();
        QTest::qWait(20);
        auto *card = panel.findChild<QWidget *>("translationParameters");
        QVERIFY2(card, "Translation parameters need a two-column card, not a full-width combo");
        auto *source = card->findChild<QLabel *>("resultSourceLanguage");
        auto *target = panel.findChild<QComboBox *>("resultTranslationTarget");
        QVERIFY(source && target);
        QCOMPARE(source->text(), QStringLiteral("自动检测"));
        QCOMPARE(target->count(), 3);
        QCOMPARE(target->itemData(0).toString(), QStringLiteral("auto"));
        QCOMPARE(target->itemData(1).toString(), QStringLiteral("zh_CN"));
        QCOMPARE(target->itemData(2).toString(), QStringLiteral("en_US"));
        QVERIFY(source->mapTo(&panel, QPoint()).x() < target->mapTo(&panel, QPoint()).x());
        QVERIFY(qAbs(source->mapTo(&panel, QPoint()).y() - target->mapTo(&panel, QPoint()).y()) < 8);
    }
    void headerAndActionsStayOutsideBodyScroll()
    {
        ResultPanel panel(QStringLiteral("翻译"), QString("Synthetic quote\n").repeated(12));
        panel.finish(QString("Synthetic answer with enough words to wrap across the result panel.\n").repeated(40), "Complete");
        panel.show();
        QTest::qWait(20);
        auto *scroll = panel.findChild<QScrollArea *>("resultScroll");
        auto *skill = panel.findChild<QComboBox *>("resultSkill");
        auto *copy = panel.findChild<QPushButton *>("copyResult");
        QVERIFY(scroll && skill && copy);
        QVERIFY2(!scroll->isAncestorOf(skill), "The task header must not scroll away");
        QVERIFY2(!scroll->isAncestorOf(copy), "The result actions must not scroll away");
        QVERIFY(scroll->isAncestorOf(panel.findChild<QPlainTextEdit *>("modelOutput")));
        QVERIFY(scroll->verticalScrollBar()->maximum() > 0);
        const auto headerPosition = skill->mapTo(&panel, QPoint());
        const auto actionPosition = copy->mapTo(&panel, QPoint());
        scroll->verticalScrollBar()->setValue(scroll->verticalScrollBar()->maximum());
        QCOMPARE(skill->mapTo(&panel, QPoint()), headerPosition);
        QCOMPARE(copy->mapTo(&panel, QPoint()), actionPosition);
    }
    void compactHorizontalActionsAndEmphasizedCopy()
    {
        ResultPanel panel(QStringLiteral("翻译"), "Synthetic selection");
        panel.finish("Synthetic answer", "Complete");
        panel.show();
        QTest::qWait(20);
        auto *copy = panel.findChild<QPushButton *>("copyResult");
        auto *regenerate = panel.findChild<QPushButton *>("regenerateResult");
        auto *followup = panel.findChild<QPushButton *>("continueAsk");
        QVERIFY(qobject_cast<QHBoxLayout *>(copy->parentWidget()->layout()));
        QCOMPARE(copy->mapTo(&panel, QPoint()).y(), regenerate->mapTo(&panel, QPoint()).y());
        QCOMPARE(copy->mapTo(&panel, QPoint()).y(), followup->mapTo(&panel, QPoint()).y());
        QVERIFY(panel.styleSheet().contains("qlineargradient"));
        QVERIFY(panel.rect().contains(followup->mapTo(&panel, followup->rect().bottomRight())));
    }
    void narrowWindowUsesVerticalActions()
    {
        ResultPanel panel(QStringLiteral("翻译"), "Synthetic selection");
        panel.finish("Synthetic answer", "Complete");
        panel.show();
        panel.resize(400, 420);
        QTest::qWait(20);
        auto *actions = panel.findChild<QWidget *>("resultActions");
        auto *layout = qobject_cast<QBoxLayout *>(actions->layout());
        QVERIFY(layout);
        QCOMPARE(layout->direction(), QBoxLayout::TopToBottom);
        const auto buttons = panel.findChildren<QPushButton *>();
        for (auto *button : buttons) {
            if (!button->isVisible()) continue;
            QVERIFY(panel.rect().contains(button->mapTo(&panel, button->rect().bottomRight())));
        }
    }
    void generationAndWritebackDisableInteractiveControls()
    {
        ResultPanel panel(QStringLiteral("翻译"), "Synthetic selection");
        panel.show();
        panel.begin({}, "Generating");
        for (const auto *name : {"resultSkill", "resultTranslationTarget", "resultPolishTone", "continueAsk"})
            QVERIFY(!panel.findChild<QWidget *>(name)->isEnabled());
        panel.findChild<QPushButton *>("continueAsk")->click();
        QVERIFY(!panel.findChild<QPlainTextEdit *>("selectionQuestion")->isVisible());
        panel.finish("Synthetic answer", "Complete");
        QVERIFY(panel.findChild<QWidget *>("resultSkill")->isEnabled());
        QVERIFY(panel.findChild<QPushButton *>("continueAsk")->isEnabled());
        panel.setWritebackAvailable(true);
        panel.setWritebackPending(true);
        QVERIFY(!panel.findChild<QWidget *>("resultSkill")->isEnabled());
        QVERIFY(!panel.findChild<QPushButton *>("continueAsk")->isEnabled());
        QVERIFY(!panel.findChild<QPushButton *>("regenerateResult")->isEnabled());
        panel.setWritebackPending(false);
    }
    void referenceExpansionKeepsExactSource()
    {
        const QString source = QStringLiteral("  Synthetic quote 🙂\n    retained indentation\n").repeated(20);
        ResultPanel panel(QStringLiteral("翻译"), source);
        panel.show();
        QTest::qWait(20);
        auto *reference = panel.findChild<QPlainTextEdit *>("selectionReference");
        auto *expand = panel.findChild<QToolButton *>("expandReference");
        const auto collapsed = reference->height();
        expand->click();
        QTest::qWait(20);
        QCOMPARE(reference->toPlainText(), source);
        QVERIFY(reference->height() > collapsed);
        QVERIFY(panel.styleSheet().contains("border-left"));
    }
    void comfortableAnswerTypography()
    {
        ResultPanel panel(QStringLiteral("解释"), "Synthetic selection");
        panel.finish("Synthetic answer\nSecond paragraph", "Complete");
        auto *output = panel.findChild<QPlainTextEdit *>("modelOutput");
        QCOMPARE(output->font().pixelSize(), 16);
        QVERIFY(output->document()->firstBlock().blockFormat().lineHeight() >= 150);
        QCOMPARE(output->verticalScrollBarPolicy(), Qt::ScrollBarAlwaysOff);
    }
    void paletteChangesRepaintCards()
    {
        ResultPanel panel(QStringLiteral("翻译"), "Synthetic selection");
        panel.show();
        QTest::qWait(20);
        auto palette = panel.palette();
        palette.setColor(QPalette::Window, QColor("#ffffff"));
        palette.setColor(QPalette::Base, QColor("#ffffff"));
        palette.setColor(QPalette::WindowText, QColor("#202534"));
        palette.setColor(QPalette::Text, QColor("#202534"));
        panel.setPalette(palette);
        QTest::qWait(20);
        const auto lightStyle = panel.styleSheet();
        palette.setColor(QPalette::Window, QColor("#20232b"));
        palette.setColor(QPalette::Base, QColor("#20232b"));
        palette.setColor(QPalette::WindowText, QColor("#f2f4ff"));
        palette.setColor(QPalette::Text, QColor("#f2f4ff"));
        panel.setPalette(palette);
        QTest::qWait(20);
        QVERIFY(!lightStyle.isEmpty());
        QVERIFY(lightStyle != panel.styleSheet());
    }
    void smallWindowRetainsComposerAndFixedActions()
    {
        ResultPanel panel(QStringLiteral("问 AI"), "Synthetic selection");
        panel.show();
        panel.resize(420, 420);
        QTest::qWait(20);
        auto *question = panel.findChild<QPlainTextEdit *>("selectionQuestion");
        auto *send = panel.findChild<QPushButton *>("sendQuestion");
        auto *scroll = panel.findChild<QScrollArea *>("resultScroll");
        QVERIFY(question->height() >= 68);
        QVERIFY(!scroll->isAncestorOf(question));
        QVERIFY(panel.rect().contains(send->mapTo(&panel, send->rect().bottomRight())));
        QCOMPARE(scroll->horizontalScrollBar()->maximum(), 0);
    }
    void normalWindowCanMinimizeRestoreAndDismiss()
    {
        ResultPanel panel(QStringLiteral("翻译"), "Synthetic selection");
        panel.show();
        QTest::qWait(20);
        panel.showMinimized();
        QVERIFY(panel.isMinimized());
        panel.showNormal();
        QVERIFY(!panel.isMinimized());
        QVERIFY(panel.isVisible());
        QSignalSpy dismissed(&panel, &ResultPanel::dismissRequested);
        panel.close();
        QCOMPARE(dismissed.size(), 1);
    }
    void englishControlsFitWithoutHorizontalScrolling()
    {
        QVERIFY(loadInterfaceTranslations(*qApp, "zh_CN"));
        QTranslator english;
        QVERIFY(english.load(":/i18n/ai-selection_en_US.qm"));
        qApp->installTranslator(&english);
        ResultPanel panel(QStringLiteral("翻译"), "Synthetic selection");
        panel.finish("Synthetic answer", "Complete");
        panel.showQuestion();
        panel.show();
        QTest::qWait(20);
        auto *scroll = panel.findChild<QScrollArea *>("resultScroll");
        QCOMPARE(scroll->horizontalScrollBar()->maximum(), 0);
        for (const auto &name : {"copyResult", "regenerateResult", "continueAsk", "sendQuestion"}) {
            auto *button = panel.findChild<QPushButton *>(name);
            QVERIFY(button);
            QVERIFY(panel.rect().contains(button->mapTo(&panel, button->rect().bottomRight())));
            QVERIFY(button->contentsRect().width() >= button->fontMetrics().horizontalAdvance(button->text()));
        }
        QVERIFY(panel.findChild<QPlainTextEdit *>("selectionQuestion")->height() >= 68);
    }
};
int main(int argc, char **argv)
{
    Selection::configureHighDpi();
    QApplication application(argc, argv);
    ResultVisualTests tests;
    return QTest::qExec(&tests, argc, argv);
}
#include "result_visual_tests.moc"
