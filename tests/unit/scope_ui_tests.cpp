#include "ui/selectionmenu.h"
#include "ui/resultpanel.h"
#include "ui/applicationinit.h"
#include "ui/featuresettings.h"
#include "ui/selectionanchor.h"
#include <QApplication>
#include <QClipboard>
#include <QHBoxLayout>
#include <QImage>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QComboBox>
#include <QListWidget>
#include <QCheckBox>
#include <QLabel>
#include <QDialog>
#include <QTimer>
#include <QTranslator>
#include <QtTest>

using namespace Selection;
class ScopeUiTests : public QObject {
    Q_OBJECT
private slots:
    void lightBlueIconHasAllSizesAndTransparentCorners()
    {
        for (const int size : {16, 24, 32, 48, 64, 128, 256, 512}) {
            const QImage image(QString(":/icons/%1x%1/ai-selection.png").arg(size));
            QVERIFY(!image.isNull());
            QCOMPARE(image.size(), QSize(size, size));
            QCOMPARE(image.pixelColor(0, 0).alpha(), 0);
            QCOMPARE(image.pixelColor(size - 1, size - 1).alpha(), 0);
            const auto background = image.pixelColor(size / 2, size / 5);
            QCOMPARE(background.alpha(), 255);
            QVERIFY(background.blue() > background.green());
            QVERIFY(background.green() > background.red());
        }
        QVERIFY(!applicationIcon().isNull());
    }
    void transientSelectionWindowsDoNotOwnResultLifetime()
    {
        QWidget settings;
        settings.setWindowIcon(applicationIcon());
        SelectionAnchor anchor(&settings);
        SelectionMenu menu(&settings);
        ResultPanel result(QStringLiteral("翻译"), "Synthetic selection");
        settings.show();
        anchor.show();
        menu.show();
        result.show();
        QCOMPARE(settings.windowType(), Qt::Window);
        QVERIFY(!settings.windowIcon().isNull());
        QCOMPARE(anchor.windowType(), Qt::Tool);
        QCOMPARE(menu.windowType(), Qt::Tool);
        auto *more = menu.findChild<QWidget *>("selectionMoreMenu");
        QVERIFY(more);
        QCOMPARE(more->windowType(), Qt::Tool);
        QCOMPARE(result.windowType(), Qt::Window);
        QVERIFY(!result.parentWidget());
        settings.hide();
        menu.hide();
        anchor.hide();
        QVERIFY(result.isVisible());
        result.hide();
        result.showNormal();
        QVERIFY(result.isVisible());
    }
    void compatibilityNoticeAndDisable()
    {
        ResultPanel panel("解释", "synthetic");
        auto *notice = panel.findChild<QLabel *>("compatibilityNotice");
        QVERIFY(notice->isHidden());
        panel.setCompatibilityNotice(true);
        panel.begin({}, "busy");
        panel.finish("complete", "done");
        QVERIFY(!notice->isHidden());
        panel.fail("failed", true);
        QVERIFY(!notice->isHidden());
        FeaturePreferences value;
        value.primaryCompatibilityAcknowledged = false;
        FeatureSettings settings(value);
        auto *enabled = settings.findChild<QCheckBox *>("primaryCompatibility");
        QVERIFY(settings.preferences().primaryCompatibilityAcknowledged);
        enabled->setChecked(false);
        QVERIFY(!settings.preferences().primaryCompatibilityAcknowledged);
        enabled->setChecked(true);
        QVERIFY(settings.preferences().primaryCompatibilityAcknowledged);
    }
    void compatibilityToggleHasInlineWarningWithoutConsent()
    {
        FeaturePreferences value;
        value.primaryCompatibility = false;
        FeatureSettings settings(value);
        settings.show();
        auto *enabled = settings.findChild<QCheckBox *>("primaryCompatibility");
        QVERIFY(enabled);
        bool modalShown = false;
        QTimer dismissModal;
        connect(&dismissModal, &QTimer::timeout, &settings, [&modalShown] {
            if (auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget())) {
                modalShown = true;
                dialog->reject();
            }
        });
        dismissModal.start(0);
        enabled->click();
        QCoreApplication::processEvents();
        QVERIFY(!modalShown);
        QVERIFY(enabled->isChecked());
        QVERIFY(settings.preferences().primaryCompatibilityAcknowledged);
        QVERIFY(!settings.findChild<QCheckBox *>("primaryCompatibilityAcknowledged"));
        auto *warning = settings.findChild<QLabel *>("primaryCompatibilityWarning");
        QVERIFY(warning);
        QVERIFY(warning->isVisible());
        QVERIFY(warning->text().contains(QStringLiteral("无法核实控件隐私属性")));
        QVERIFY(warning->text().contains(QStringLiteral("关闭兼容取词")));
        enabled->click();
        QCoreApplication::processEvents();
        QVERIFY(!modalShown);
        QVERIFY(!settings.preferences().primaryCompatibility);
        QVERIFY(!settings.preferences().primaryCompatibilityAcknowledged);
        QVERIFY(warning->isVisible());
    }
    void fcitxWritebackOnlyUsesCompleteResult()
    {
        ResultPanel panel(QStringLiteral("翻译"), "original");
        auto *writeback = panel.findChild<QPushButton *>("fcitxWriteback");
        QVERIFY(writeback->isHidden());
        panel.setWritebackAvailable(true);
        QVERIFY(!writeback->isEnabled());
        panel.begin({}, "busy");
        panel.updateText("partial");
        QSignalSpy requested(&panel, &ResultPanel::writebackRequested);
        writeback->click();
        QCOMPARE(requested.size(), 0);
        const QString complete = QStringLiteral("  中文🙂\n    spacing  ");
        panel.finish(complete, "done");
        writeback->click();
        QCOMPARE(requested.size(), 1);
        QCOMPARE(requested.first().first().toString(), complete);
        panel.setWritebackPending(true);
        QVERIFY(!writeback->isEnabled());
        QVERIFY(!panel.findChild<QPushButton *>("regenerateResult")->isEnabled());
        panel.writebackFinished("COMMIT_SENT");
        QVERIFY(writeback->isHidden());
        panel.setWritebackAvailable(true);
        panel.fail("failed", true);
        QVERIFY(!writeback->isEnabled());
    }
    void featureSettingsEditReorderAndReset()
    {
        FeatureSettings settings(FeaturePreferences{});
        auto *defaults = settings.findChild<QListWidget *>("defaultSkills");
        defaults->setCurrentRow(0);
        settings.findChild<QPushButton *>("moveSkillDown")->click();
        QCOMPARE(settings.preferences().defaultSkills.first(), QStringLiteral("翻译"));
        auto *prompt = settings.findChild<QPlainTextEdit *>("promptTemplate");
        prompt->setPlainText("Synthetic custom template");
        auto *skill = settings.findChild<QComboBox *>("promptSkill");
        skill->setCurrentIndex(1);
        skill->setCurrentIndex(0);
        QCOMPARE(prompt->toPlainText(), "Synthetic custom template");
        settings.findChild<QPushButton *>("resetPrompt")->click();
        QVERIFY(!settings.preferences().templates.contains("解释"));
        defaults->item(0)->setCheckState(Qt::Unchecked);
        QCOMPARE(settings.preferences().validate(), "DEFAULT_SKILLS_COUNT");
    }
    void featureSettingsSetPreferencesResetsDraft()
    {
        FeaturePreferences draft;
        draft.defaultSkills = {"问 AI", "解释", "翻译", "润色"};
        draft.moreSkills = {"总结"};
        draft.templates.insert("解释", "Synthetic explanation template");
        draft.translationTarget = "en_US";
        draft.polishTone = "academic";
        draft.cloudUploads = false;
        draft.confirmCloud = true;
        draft.blockSensitive = true;
        draft.primaryCompatibility = false;
        draft.primaryCompatibilityAcknowledged = true;

        FeatureSettings settings(FeaturePreferences{});
        settings.findChild<QComboBox *>("promptSkill")->setCurrentIndex(
            settings.findChild<QComboBox *>("promptSkill")->findData("翻译"));
        settings.findChild<QPlainTextEdit *>("promptTemplate")->setPlainText("discarded draft");
        settings.findChild<QCheckBox *>("cloudUploads")->setChecked(true);
        settings.findChild<QComboBox *>("translationTarget")->setCurrentIndex(0);
        settings.showFeedback("stale feedback");
        QSignalSpy saved(&settings, &FeatureSettings::saveRequested);
        QSignalSpy promptEdited(settings.findChild<QPlainTextEdit *>("promptTemplate"), &QPlainTextEdit::textChanged);

        settings.setPreferences(draft);

        QCOMPARE(settings.preferences().defaultSkills, draft.defaultSkills);
        QCOMPARE(settings.preferences().moreSkills, draft.moreSkills);
        QCOMPARE(settings.preferences().templates, draft.templates);
        QCOMPARE(settings.preferences().translationTarget, draft.translationTarget);
        QCOMPARE(settings.preferences().polishTone, draft.polishTone);
        QCOMPARE(settings.preferences().cloudUploads, draft.cloudUploads);
        QCOMPARE(settings.preferences().confirmCloud, draft.confirmCloud);
        QCOMPARE(settings.preferences().blockSensitive, draft.blockSensitive);
        QCOMPARE(settings.preferences().primaryCompatibility, draft.primaryCompatibility);
        QVERIFY(!settings.preferences().primaryCompatibilityAcknowledged);
        QCOMPARE(settings.findChild<QComboBox *>("promptSkill")->currentData().toString(), QStringLiteral("解释"));
        QCOMPARE(settings.findChild<QPlainTextEdit *>("promptTemplate")->toPlainText(),
            QStringLiteral("Synthetic explanation template"));
        QVERIFY(settings.findChild<QLabel *>("featureSettingsFeedback")->text().isEmpty());
        QCOMPARE(saved.size(), 0);
        QCOMPARE(promptEdited.size(), 0);
    }
    void featureSettingsRepeatedResetRestoresDefaultsAndCompatibility()
    {
        FeatureSettings settings(FeaturePreferences{});
        FeatureSettings baseline(FeaturePreferences{});
        auto *skill = settings.findChild<QComboBox *>("promptSkill");
        auto *prompt = settings.findChild<QPlainTextEdit *>("promptTemplate");
        auto *baselineSkill = baseline.findChild<QComboBox *>("promptSkill");
        auto *baselinePrompt = baseline.findChild<QPlainTextEdit *>("promptTemplate");
        auto *defaults = settings.findChild<QListWidget *>("defaultSkills");
        auto *more = settings.findChild<QListWidget *>("moreSkills");
        auto *compatibility = settings.findChild<QCheckBox *>("primaryCompatibility");
        defaults->setCurrentRow(0);
        settings.findChild<QPushButton *>("moveSkillDown")->click();
        prompt->setPlainText("discarded explanation");
        skill->setCurrentIndex(skill->findData("翻译"));
        prompt->setPlainText("discarded translation");
        settings.preferences();

        FeaturePreferences accepted;
        accepted.primaryCompatibilityAcknowledged = false;
        settings.setPreferences(accepted);
        QVERIFY(settings.preferences().primaryCompatibilityAcknowledged);
        QCOMPARE(prompt->toPlainText(), baselinePrompt->toPlainText());
        skill->setCurrentIndex(skill->findData("翻译"));
        baselineSkill->setCurrentIndex(baselineSkill->findData("翻译"));
        QCOMPARE(prompt->toPlainText(), baselinePrompt->toPlainText());
        QVERIFY(settings.preferences().templates.isEmpty());

        compatibility->setChecked(false);
        settings.setPreferences(FeaturePreferences{});
        QVERIFY(compatibility->isChecked());
        QVERIFY(settings.preferences().primaryCompatibilityAcknowledged);
        QCOMPARE(defaults->count(), FeaturePreferences::skills().size());
        QCOMPARE(more->count(), FeaturePreferences::skills().size());
        QCOMPARE(settings.preferences().defaultSkills, FeaturePreferences{}.defaultSkills);
        QCOMPARE(settings.preferences().moreSkills, FeaturePreferences{}.moreSkills);
        for (int index = 0; index < more->count(); ++index) {
            const auto *item = more->item(index);
            const bool inDefaults = FeaturePreferences{}.defaultSkills.contains(item->data(Qt::UserRole).toString());
            QCOMPARE(bool(item->flags() & Qt::ItemIsEnabled), !inDefaults);
        }
    }
    void configuredMenusAndAnimatedAnchor()
    {
        FeaturePreferences configuration;
        configuration.defaultSkills = {"问 AI", "解释", "翻译", "润色"};
        configuration.moreSkills = {"总结"};
        SelectionMenu menu(nullptr, configuration);
        QStringList labels;
        for (auto *button : menu.findChildren<QPushButton *>(QString(), Qt::FindDirectChildrenOnly)) labels << button->text();
        QCOMPARE(labels.mid(1, 4), configuration.defaultSkills);
        auto *more = menu.findChild<QWidget *>("selectionMoreMenu");
        QCOMPARE(more->findChildren<QPushButton *>().size(), 3);
        SelectionAnchor anchor;
        anchor.show();
        QCOMPARE(anchor.size(), QSize(42, 42));
        QTRY_VERIFY(anchor.reveal() >= 0.99);
        QVERIFY(anchor.windowFlags() & Qt::WindowDoesNotAcceptFocus);
    }
    void menuHasExactlyFourDefaultSkills()
    {
        SelectionMenu menu;
        menu.openAt(QPoint(980, 740), QRect(0, 0, 1024, 768));
        QVERIFY(menu.geometry().right() < 1024 && menu.geometry().bottom() < 768);
        QVERIFY(qobject_cast<QHBoxLayout *>(menu.layout()));
        QStringList labels;
        for (auto *button : menu.findChildren<QPushButton *>(QString(), Qt::FindDirectChildrenOnly)) labels << button->text();
        QCOMPARE(labels, QStringList({QStringLiteral("⠿"), QStringLiteral("解释"), QStringLiteral("翻译"), QStringLiteral("总结"), QStringLiteral("扩写"), QStringLiteral("更多"), QStringLiteral("×")}));
        auto *handle = menu.findChild<QPushButton *>("dragHandle");
        QCOMPARE(handle->toolTip(), QStringLiteral("拖拽移动划词窗口"));
        QCOMPARE(handle->cursor().shape(), Qt::OpenHandCursor);
        QVERIFY(menu.windowFlags() & Qt::WindowDoesNotAcceptFocus);
        QSignalSpy requested(&menu, &SelectionMenu::skillRequested);
        menu.findChildren<QPushButton *>(QString(), Qt::FindDirectChildrenOnly).at(1)->click();
        QCOMPARE(requested.first().first().toString(), QStringLiteral("解释"));
    }
    void menuCloseButtonIsVisibleAndAccessible_data()
    {
        QTest::addColumn<bool>("english");
        QTest::addColumn<QString>("label");
        QTest::newRow("Chinese") << false << QStringLiteral("关闭");
        QTest::newRow("English") << true << QStringLiteral("Close");
    }
    void menuCloseButtonIsVisibleAndAccessible()
    {
        QFETCH(bool, english);
        QFETCH(QString, label);
        class CloseTranslator : public QTranslator {
        public:
            bool isEmpty() const override { return false; }
            QString translate(const char *context, const char *source, const char *, int) const override
            {
                if (qstrcmp(context, "Selection::SelectionMenu") == 0 && qstrcmp(source, "关闭") == 0)
                    return QStringLiteral("Close");
                return {};
            }
        } translator;
        if (english) QVERIFY(QApplication::installTranslator(&translator));
        SelectionMenu menu;
        menu.openAt(QPoint(100, 100), QRect(0, 0, 1024, 768));
        auto *close = menu.findChild<QPushButton *>("closeButton", Qt::FindDirectChildrenOnly);
        QVERIFY(close);
        QVERIFY(close->isVisible());
        QCOMPARE(close->text(), QStringLiteral("×"));
        QCOMPARE(close->accessibleName(), label);
        QCOMPARE(close->toolTip(), label);
        QCOMPARE(close->size(), QSize(32, 32));
        QCOMPARE(close->focusPolicy(), Qt::NoFocus);
        QCOMPARE(menu.layout()->itemAt(menu.layout()->count() - 1)->widget(), close);
        QVERIFY(menu.windowFlags() & Qt::WindowDoesNotAcceptFocus);
        QVERIFY(menu.testAttribute(Qt::WA_ShowWithoutActivating));
    }
    void menuCloseButtonOnlyRequestsDismissal()
    {
        SelectionMenu menu;
        menu.openAt(QPoint(100, 100), QRect(0, 0, 1024, 768));
        auto *close = menu.findChild<QPushButton *>("closeButton");
        QVERIFY(close);
        auto *submenu = menu.findChild<QWidget *>("selectionMoreMenu");
        menu.findChild<QPushButton *>("moreButton")->click();
        QVERIFY(submenu->isVisible());
        QSignalSpy dismissed(&menu, &SelectionMenu::dismissRequested);
        QSignalSpy skill(&menu, &SelectionMenu::skillRequested);
        QSignalSpy hidden(&menu, &SelectionMenu::hideSourceRequested);
        QSignalSpy settings(&menu, &SelectionMenu::settingsRequested);
        const auto position = menu.pos();
        QTest::mouseClick(close, Qt::LeftButton);
        QCOMPARE(dismissed.size(), 1);
        QCOMPARE(skill.size(), 0);
        QCOMPARE(hidden.size(), 0);
        QCOMPARE(settings.size(), 0);
        QCOMPARE(menu.pos(), position);
        QCOMPARE(menu.findChild<QPushButton *>("dragHandle")->cursor().shape(), Qt::OpenHandCursor);
        QVERIFY(menu.isVisible());
        QVERIFY(submenu->isVisible());
        connect(&menu, &SelectionMenu::dismissRequested, &menu, &QWidget::hide);
        QTest::mouseClick(close, Qt::LeftButton);
        QCOMPARE(dismissed.size(), 2);
        QVERIFY(!menu.isVisible());
        QVERIFY(!submenu->isVisible());
    }
    void prototypeMenuMetricsAndHoverState()
    {
        SelectionMenu menu;
        menu.openAt(QPoint(100, 100), QRect(0, 0, 1024, 768));
        auto *handle = menu.findChild<QPushButton *>("dragHandle");
        QCOMPARE(handle->size(), QSize(32, 32));
        QVERIFY(menu.testAttribute(Qt::WA_TranslucentBackground));
        QVERIFY(menu.styleSheet().contains("border-radius"));
        menu.findChild<QPushButton *>("moreButton")->click();
        auto *more = menu.findChild<QWidget *>("selectionMoreMenu");
        QVERIFY(more->width() >= 198);
        QVERIFY(more->testAttribute(Qt::WA_TranslucentBackground));
        const QPoint before = more->pos();
        QTest::mousePress(handle, Qt::LeftButton);
        const QPoint global = handle->mapToGlobal(handle->rect().center()) + QPoint(80, 60);
        QMouseEvent move(QEvent::MouseMove, handle->mapFromGlobal(global), global,
            Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(handle, &move);
        QVERIFY(more->isVisible());
        QVERIFY(more->pos() != before);
        QTest::mouseRelease(handle, Qt::LeftButton);
    }
    void moreMenuIsGroupedAndScreenBounded()
    {
        SelectionMenu menu;
        menu.openAt(QPoint(980, 740), QRect(0, 0, 1024, 768));
        auto *submenu = menu.findChild<QWidget *>("selectionMoreMenu");
        QVERIFY(!submenu->isVisible());
        menu.findChild<QPushButton *>("moreButton")->click();
        QVERIFY(submenu->isVisible());
        QVERIFY(submenu->geometry().right() < 1024 && submenu->geometry().bottom() < 768);
        QStringList labels;
        for (auto *button : submenu->findChildren<QPushButton *>()) labels << button->text();
        QCOMPARE(labels, QStringList({QStringLiteral("润色"), QStringLiteral("问 AI"), QStringLiteral("对此应用隐藏"), QStringLiteral("更多设置")}));
        QVERIFY(submenu->layout()->itemAt(2)->widget()->inherits("QFrame"));
        QSignalSpy hidden(&menu, &SelectionMenu::hideSourceRequested);
        QSignalSpy settings(&menu, &SelectionMenu::settingsRequested);
        submenu->findChildren<QPushButton *>().at(2)->click();
        submenu->findChildren<QPushButton *>().at(3)->click();
        QCOMPARE(hidden.size(), 1);
        QCOMPARE(settings.size(), 1);
        menu.hide();
        QVERIFY(!submenu->isVisible());
    }
    void moreMenuFlipsAtHorizontalEdges()
    {
        for (const QPoint position : {QPoint(0, 240), QPoint(980, 240)}) {
            SelectionMenu menu;
            const QRect screen(0, 0, 1024, 768);
            menu.openAt(position, screen);
            auto *submenu = menu.findChild<QWidget *>("selectionMoreMenu");
            menu.findChild<QPushButton *>("moreButton")->click();
            QVERIFY(submenu->isVisible());
            QVERIFY(screen.contains(submenu->geometry()));
            QVERIFY(!submenu->geometry().intersects(QRect(menu.pos(), menu.size())));
        }
    }
    void dragClampsToSourceAndResetsOnNewSelection()
    {
        SelectionMenu menu;
        const QRect source(100, 100, 800, 500);
        menu.openAt(QPoint(120, 120), QRect(0, 0, 1024, 768), source);
        auto *handle = menu.findChild<QPushButton *>("dragHandle");
        QTest::mousePress(handle, Qt::LeftButton);
        QCOMPARE(handle->cursor().shape(), Qt::ClosedHandCursor);
        const QPoint global(2000, 2000);
        QMouseEvent move(QEvent::MouseMove, handle->mapFromGlobal(global), global, Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(handle, &move);
        QVERIFY(source.contains(menu.geometry()));
        QTest::mouseRelease(handle, Qt::LeftButton);
        QCOMPARE(handle->cursor().shape(), Qt::OpenHandCursor);
        menu.openAt(QPoint(130, 130), QRect(0, 0, 1024, 768), source);
        QCOMPARE(menu.pos(), QPoint(130, 130));
        QCOMPARE(SelectionMenu::boundedPosition(QPoint(-50, 900), QSize(100, 100), QRect(-800, 0, 800, 600)), QPoint(-100, 500));
    }
    void resultCopyIsExactAndOnlyComplete()
    {
        ResultPanel panel(QStringLiteral("解释"), QStringLiteral("引用内容"));
        panel.show();
        auto *copy = panel.findChild<QPushButton *>("copyResult");
        QVERIFY(!copy->isEnabled());
        panel.begin({}, QStringLiteral("请求中"));
        panel.updateText(QStringLiteral("部分回答"));
        QVERIFY(!copy->isEnabled());
        const QString answer = QStringLiteral("  第一行\r\n    第二行\n");
        panel.finish(answer, QStringLiteral("已完成"));
        QVERIFY(copy->isEnabled());
        copy->click();
        QCOMPARE(QApplication::clipboard()->text(), answer);
        QCOMPARE(panel.findChild<QLabel *>("resultStatus")->text(), QStringLiteral("已复制到剪贴板。"));
        panel.fail(QStringLiteral("请求失败"), true);
        QVERIFY(!copy->isEnabled());
        QCOMPARE(panel.findChild<QPushButton *>("regenerateResult")->text(), QStringLiteral("重试"));
    }
    void followupDoesNotSendUntilExplicitSubmit()
    {
        ResultPanel panel(QStringLiteral("解释"), QStringLiteral("引用内容"));
        panel.show();
        QSignalSpy requested(&panel, &ResultPanel::questionRequested);
        auto *question = panel.findChild<QPlainTextEdit *>("selectionQuestion");
        QVERIFY(!question->isVisible());
        panel.findChild<QPushButton *>("continueAsk")->click();
        QVERIFY(question->isVisible());
        QCOMPARE(requested.size(), 0);
        panel.findChild<QPushButton *>("sendQuestion")->click();
        QCOMPARE(requested.size(), 0);
        question->setPlainText(QStringLiteral("补充问题"));
        QTest::keyClick(question, Qt::Key_Return, Qt::ControlModifier);
        QCOMPARE(requested.size(), 1);
        QCOMPARE(requested.first().first().toString(), QStringLiteral("补充问题"));
        panel.begin(QStringLiteral("本会话第一轮"), QStringLiteral("请求中"));
        QVERIFY(!panel.findChild<QPushButton *>("sendQuestion")->isEnabled());
        QVERIFY(panel.findChild<QPlainTextEdit *>("conversationHistory")->isVisible());
        QSignalSpy stopped(&panel, &ResultPanel::stopRequested);
        panel.findChild<QPushButton *>("stopGeneration")->click();
        QCOMPARE(stopped.size(), 1);
    }
    void escapeClosesFromChildWidget()
    {
        ResultPanel panel(QStringLiteral("问 AI"), QStringLiteral("引用"));
        panel.show();
        QSignalSpy dismissed(&panel, &ResultPanel::dismissRequested);
        QTest::keyClick(panel.findChild<QPlainTextEdit *>("selectionQuestion"), Qt::Key_Escape);
        QCOMPARE(dismissed.size(), 1);
    }
};
int main(int argc, char **argv)
{
    Selection::configureHighDpi();
    QApplication application(argc, argv);
    ScopeUiTests tests;
    return QTest::qExec(&tests, argc, argv);
}
#include "scope_ui_tests.moc"
