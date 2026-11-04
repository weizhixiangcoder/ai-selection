#include "app/appidentity.h"
#include "ai/conversation.h"
#include "ui/applicationinit.h"
#include "ui/resultpanel.h"
#include "ui/selectionmenu.h"
#include "ui/featuresettings.h"
#include "ui/selectionanchor.h"
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QToolButton>
#include <QScrollArea>
#include <QComboBox>
#include <QCheckBox>
#include <QLabel>
#include <QTemporaryDir>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QTranslator>
#include <QtTest>

using namespace Selection;
class InterfaceTests : public QObject {
    Q_OBJECT
private slots:
    void applicationNamesHaveStableExecutableIdentity()
    {
        QTemporaryDir temporary;
        QVERIFY(temporary.isValid());
        QVERIFY(QDir().mkpath(temporary.path() + "/applications"));
        QFile entry(temporary.path() + "/applications/synthetic.desktop");
        QVERIFY(entry.open(QIODevice::WriteOnly));
        entry.write("[Desktop Entry]\nType=Application\nName=Synthetic Editor\nName[zh_CN]=合成编辑器\nExec=\""
            + QCoreApplication::applicationFilePath().toUtf8() + "\" %U\n");
        entry.close();
        QCOMPARE(applicationDisplayName(QCoreApplication::applicationFilePath(), "en_US", {temporary.path()}), "Synthetic Editor");
        QCOMPARE(applicationDisplayName(QCoreApplication::applicationFilePath(), "zh_CN", {temporary.path()}), QStringLiteral("合成编辑器"));
        QCOMPARE(applicationDisplayName("/synthetic/missing-editor", "en_US"), "missing-editor");
        QCOMPARE(applicationDisplayText("Synthetic Editor", "/synthetic/editor"), "Synthetic Editor\n/synthetic/editor");
    }
    void credentialFeedbackTranslations_data()
    {
        QTest::addColumn<QString>("source");
        QTest::addColumn<QString>("translation");
        QTest::newRow("notice") << QStringLiteral("API Key 默认隐藏；点击“显示”可查看输入内容或已保存的 Key。留空可保持原 Key 不变。")
            << QStringLiteral("API keys are hidden by default. Click Show to view your input or the saved key. Leave the field empty to keep the saved key.");
        QTest::newRow("show") << QStringLiteral("显示") << QStringLiteral("Show");
        QTest::newRow("hide") << QStringLiteral("隐藏") << QStringLiteral("Hide");
        QTest::newRow("show-accessible") << QStringLiteral("显示 API Key") << QStringLiteral("Show API key");
        QTest::newRow("hide-accessible") << QStringLiteral("隐藏 API Key") << QStringLiteral("Hide API key");
        QTest::newRow("saved") << QStringLiteral("API Key 已保存。") << QStringLiteral("API key saved.");
        QTest::newRow("save-failed") << QStringLiteral("API Key 保存或删除失败；输入框已保留，请重试。")
            << QStringLiteral("Failed to save or delete the API key. Your input is kept. Please try again.");
        QTest::newRow("load-failed") << QStringLiteral("API Key 配置读取失败；请重新填写并保存。")
            << QStringLiteral("Failed to load API key configuration. Enter and save it again.");
    }
    void credentialFeedbackTranslations()
    {
        QFETCH(QString, source);
        QFETCH(QString, translation);
        QTranslator translator;
        QVERIFY(translator.load(QStringLiteral(":/i18n/ai-selection_en_US.qm")));
        QVERIFY(qApp->installTranslator(&translator));
        const auto cleanup = qScopeGuard([&] { qApp->removeTranslator(&translator); });
        QCOMPARE(QCoreApplication::translate("Selection::Controller", source.toUtf8().constData()), translation);
    }
    void englishCatalogPreservesSkillIdsAndUserContent()
    {
        QCOMPARE(interfaceLanguage("zh_CN"), "zh_CN");
        QCOMPARE(interfaceLanguage("en_US"), "en_US");
        QVERIFY(loadInterfaceTranslations(*qApp, "en_US"));
        FeatureSettings features(FeaturePreferences{});
        QCOMPARE(features.findChild<QPushButton *>("saveFeatureSettings")->text(), "Save selection feature settings");
        QCOMPARE(features.findChild<QComboBox *>("translationTarget")->itemText(2), "English");
        QVERIFY(features.findChild<QCheckBox *>("primaryCompatibility")->text().startsWith("Enable PRIMARY"));
        QCOMPARE(QCoreApplication::translate("Selection::Controller", "首次使用兼容取词"), "First use of compatibility capture");
        const auto overview = QCoreApplication::translate("Selection::Controller", "登录桌面后后台运行，默认云端 GPT；也可切换本地 Ollama。\n只有点击技能/发送问题时才发送选区和问题；追问会携带本次会话已完成的问答。云端请求可能产生 API 费用。\n当前仅面向已适配的 X11 桌面会话，不保存历史。Fcitx兼容写回需桥接插件，不保证原子替换；独立插入尚未实现。");
        QVERIFY(overview.startsWith("Runs in the background"));
        QVERIFY(!overview.contains(QRegularExpression(QStringLiteral("\\bDDE\\b"), QRegularExpression::CaseInsensitiveOption)));
        QVERIFY(!overview.contains("deepin", Qt::CaseInsensitive));
        QVERIFY(!features.findChild<QCheckBox *>("primaryCompatibilityAcknowledged"));
        QVERIFY(features.findChild<QLabel *>("primaryCompatibilityWarning")->text().startsWith("Recognized password"));
        SelectionAnchor anchor;
        QCOMPARE(anchor.accessibleName(), "Open AI selection menu");
        SelectionMenu menu;
        QCOMPARE(menu.findChild<QPushButton *>("moreButton")->text(), "More");
        QCOMPARE(menu.findChild<QPushButton *>("closeButton")->text(), QStringLiteral("×"));
        QCOMPARE(menu.findChild<QPushButton *>("closeButton")->accessibleName(), "Close");
        QStringList labels;
        for (auto *button : menu.findChildren<QPushButton *>(QString(), Qt::FindDirectChildrenOnly)) labels << button->text();
        QCOMPARE(labels.mid(1, 4), QStringList({"Explain", "Translate", "Summarize", "Expand"}));
        QSignalSpy skill(&menu, &SelectionMenu::skillRequested);
        menu.findChildren<QPushButton *>(QString(), Qt::FindDirectChildrenOnly).at(2)->click();
        QCOMPARE(skill.first().first().toString(), QStringLiteral("翻译"));
        ResultPanel panel(QStringLiteral("翻译"), QStringLiteral("【翻译】User text"));
        QVERIFY(panel.findChild<QLabel *>("compatibilityNotice")->text().startsWith("Compatibility capture:"));
        QCOMPARE(panel.findChild<QPushButton *>("copyResult")->text(), "Copy");
        QCOMPARE(panel.findChild<QComboBox *>("resultSkill")->currentText(), "Translate");
        QCOMPARE(panel.findChild<QComboBox *>("resultSkill")->currentData().toString(), QStringLiteral("翻译"));
        QCOMPARE(panel.findChild<QComboBox *>("resultTranslationTarget")->itemText(2), "English");
        QCOMPARE(panel.findChild<QComboBox *>("resultPolishTone")->itemText(1), "Formal");
        auto *expand = panel.findChild<QToolButton *>("expandReference");
        QCOMPARE(expand->text(), "Expand source");
        expand->click();
        QCOMPARE(expand->text(), "Collapse source");
        QCOMPARE(panel.findChild<QPushButton *>("fcitxWriteback")->text(), "Write back / Replace (Fcitx)");
        QCOMPARE(panel.findChild<QPlainTextEdit *>("selectionReference")->toPlainText(), QStringLiteral("【翻译】User text"));
        Conversation conversation;
        conversation.reset("Synthetic material");
        QVERIFY(conversation.prepare(QStringLiteral("翻译")).isEmpty());
        QVERIFY(conversation.complete(QStringLiteral("【翻译】Answer")));
        QVERIFY(conversation.prepare(QStringLiteral("问 AI"), QStringLiteral("【翻译】Question")).isEmpty());
        const auto history = conversation.historyText(skillLabel);
        QVERIFY(history.startsWith(QStringLiteral("【Translate】")));
        QVERIFY(history.contains(QStringLiteral("【翻译】Answer")));
        panel.begin(history, "Synthetic status");
        QCOMPARE(panel.findChild<QPlainTextEdit *>("conversationHistory")->toPlainText(), history);
        QVERIFY(QCoreApplication::translate("Selection::Controller", "保存模型配置") != QStringLiteral("保存模型配置"));
        ResultPanel questionPanel(QStringLiteral("问 AI"), "Synthetic source");
        questionPanel.setCompatibilityNotice(true);
        questionPanel.show();
        QCoreApplication::processEvents();
        auto *scroll = questionPanel.findChild<QScrollArea *>("resultScroll");
        QVERIFY(scroll && scroll->widgetResizable());
        QVERIFY(questionPanel.findChild<QPlainTextEdit *>("modelOutput")->isHidden());
        QVERIFY(questionPanel.findChild<QPlainTextEdit *>("selectionQuestion")->height() >= 60);
    }
};
int main(int argc, char **argv)
{
    configureHighDpi();
    QApplication application(argc, argv);
    InterfaceTests tests;
    return QTest::qExec(&tests, argc, argv);
}
#include "interface_tests.moc"
