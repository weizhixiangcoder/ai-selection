#include "app/controller.h"
#include "app/startup.h"
#include "ui/applicationinit.h"
#include "ui/featuresettings.h"
#include <DApplication>
#include <QtTest>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QListWidget>
#include <QStackedWidget>
#include <QDir>
#include <QCheckBox>
#include <QComboBox>
#include <QPlainTextEdit>
#include <QPalette>
#include <QScrollBar>
#include <QTranslator>
#include <QScopeGuard>
#include <QRegularExpression>
#include <QJsonDocument>
#include <QTemporaryFile>
#include <QIcon>
#include <cstdio>
#include <unistd.h>

using namespace Selection;
class SettingsLogCapture {
public:
    SettingsLogCapture()
    {
        if (!file_.open()) return;
        std::fflush(stderr);
        previous_ = ::dup(STDERR_FILENO);
        if (previous_ >= 0) ::dup2(file_.handle(), STDERR_FILENO);
    }
    ~SettingsLogCapture()
    {
        if (previous_ < 0) return;
        std::fflush(stderr);
        ::dup2(previous_, STDERR_FILENO);
        ::close(previous_);
    }
    QList<QJsonObject> records(const QString &prefix = "settings.skills.init.")
    {
        std::fflush(stderr);
        file_.seek(0);
        QList<QJsonObject> records;
        for (const auto &line : file_.readAll().split('\n')) {
            const auto record = QJsonDocument::fromJson(line).object();
            if (record.value("event").toString().startsWith(prefix)) records.append(record);
        }
        return records;
    }
private:
    QTemporaryFile file_;
    int previous_ = -1;
};
class CloseSettingsAfterPaint : public QObject {
public:
    explicit CloseSettingsAfterPaint(QWidget *window) : window_(window) {}
    bool eventFilter(QObject *, QEvent *event) override
    {
        if (event->type() == QEvent::Paint && !scheduled_) {
            scheduled_ = true;
            window_->hide();
        }
        return false;
    }
private:
    QWidget *window_;
    bool scheduled_ = false;
};
class SettingsFeedbackTests : public QObject {
    Q_OBJECT
private slots:
    void missingCloudCredentialDoesNotOpenSettings()
    {
        QSettings settings("internal.ai-selection", "ai-selection-dev");
        settings.clear();
        settings.setValue("ai/mode", "cloud");
        Controller controller(true);
        QWidget *window = nullptr;
        for (auto *widget : QApplication::topLevelWidgets())
            if (widget->findChild<QPushButton *>("saveSettings")) { window = widget; break; }
        QVERIFY(window);
        QVERIFY(!window->isVisible());
        QTest::qWait(25);
        QVERIFY(!window->isVisible());
    }
    void settingsHaveDedicatedApplicationIcon()
    {
        Controller controller(true);
        QWidget *window = nullptr;
        for (auto *widget : QApplication::topLevelWidgets()) {
            if (widget->findChild<QPushButton *>("saveSettings")) { window = widget; break; }
        }
        QVERIFY(window);
        QVERIFY(!window->windowIcon().isNull());
        QVERIFY(!applicationIcon().isNull());
        for (const auto size : {16, 24, 32, 48, 64, 128, 256, 512}) {
            const auto pixmap = window->windowIcon().pixmap(size, size);
            QVERIFY(!pixmap.isNull());
            QVERIFY(pixmap.width() <= size && pixmap.height() <= size);
            QVERIFY(pixmap.width() >= size && pixmap.height() >= size);
        }
    }
    void autostartUsesDedicatedApplicationIcon()
    {
        QVERIFY(setAutostartEnabled(true));
        const auto path = qEnvironmentVariable("XDG_CONFIG_HOME") + "/autostart/ai-selection.desktop";
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QVERIFY(QString::fromUtf8(file.readAll()).contains("Icon=ai-selection"));
        QVERIFY(QFile::remove(path));
    }
    void skillsPrewarmOnlyAfterSettingsAreShown()
    {
        SettingsLogCapture logs;
        Controller controller(true);
        QWidget *window = nullptr;
        for (auto *widget : QApplication::topLevelWidgets()) {
            if (widget->findChild<QPushButton *>("saveSettings")) { window = widget; break; }
        }
        QVERIFY(window);
        QTest::qWait(250);
        QVERIFY(!window->findChild<FeatureSettings *>());
        controller.showSettings();
        QVERIFY(!window->findChild<FeatureSettings *>());
        QTRY_VERIFY(window->findChild<FeatureSettings *>());
        auto *features = window->findChild<FeatureSettings *>();
        QCOMPARE(window->findChild<QListWidget *>("settingsNavigation")->currentRow(), 0);
        QCOMPARE(logs.records().size(), 2);
        controller.showSettings(Controller::SettingsPage::Skills);
        QTest::qWait(250);
        QCOMPARE(window->findChild<FeatureSettings *>(), features);
        QCOMPARE(logs.records().size(), 2);
    }
    void closingSettingsCancelsPendingPrewarm()
    {
        Controller controller(true);
        controller.showSettings();
        QWidget *window = nullptr;
        for (auto *widget : QApplication::topLevelWidgets()) {
            if (widget->findChild<QPushButton *>("saveSettings")) { window = widget; break; }
        }
        QVERIFY(window);
        window->findChild<QPushButton *>("cancelSettings")->click();
        QTest::qWait(250);
        QVERIFY(!window->isVisible());
        QVERIFY(!window->findChild<FeatureSettings *>());
        controller.showSettings();
        QTRY_VERIFY(window->findChild<FeatureSettings *>());
    }
    void closingSkillsPageInvalidatesReadyCallback()
    {
        SettingsLogCapture logs;
        Controller controller(true);
        controller.showSettings();
        QWidget *window = nullptr;
        for (auto *widget : QApplication::topLevelWidgets()) {
            if (widget->findChild<QPushButton *>("saveSettings")) { window = widget; break; }
        }
        QVERIFY(window);
        QTRY_VERIFY(window->findChild<FeatureSettings *>());
        CloseSettingsAfterPaint closeAfterPaint(window);
        window->findChild<FeatureSettings *>()->installEventFilter(&closeAfterPaint);
        controller.showSettings(Controller::SettingsPage::Skills);
        auto pageRecords = [&logs] {
            QList<QJsonObject> result;
            for (const auto &record : logs.records("settings.page."))
                if (record.value("code") == "SKILLS") result.append(record);
            return result;
        };
        QTRY_VERIFY(!window->isVisible());
        QTest::qWait(50);
        QCOMPARE(pageRecords().size(), 2);
        controller.showSettings(Controller::SettingsPage::Skills);
        QTRY_COMPARE(pageRecords().size(), 5);
        QCOMPARE(pageRecords().at(2).value("event"), "settings.page.selected");
        QCOMPARE(pageRecords().at(3).value("event"), "settings.page.first_paint");
        QCOMPARE(pageRecords().at(4).value("event"), "settings.page.ready");
    }
    void cachedSkillsPageReportsPaintAndReady()
    {
        SettingsLogCapture logs;
        Controller controller(true);
        controller.showSettings();
        QWidget *window = nullptr;
        for (auto *widget : QApplication::topLevelWidgets()) {
            if (widget->findChild<QPushButton *>("saveSettings")) { window = widget; break; }
        }
        QVERIFY(window);
        controller.showSettings(Controller::SettingsPage::Skills);
        auto readyRecords = [&logs] {
            QList<QJsonObject> result;
            for (const auto &record : logs.records("settings.page."))
                if (record.value("code") == "SKILLS") result.append(record);
            return result;
        };
        QTRY_COMPARE(readyRecords().size(), 3);
        const auto records = readyRecords();
        QCOMPARE(records.at(0).value("event"), "settings.page.selected");
        QCOMPARE(records.at(1).value("event"), "settings.page.first_paint");
        QCOMPARE(records.at(2).value("event"), "settings.page.ready");
        QVERIFY(records.at(2).value("elapsed_ms").toInteger() >= records.at(1).value("elapsed_ms").toInteger());
        for (const auto &record : records) {
            if (record.value("event") != "settings.page.selected") {
                QVERIFY(record.value("elapsed_ms").isDouble());
            }
            QVERIFY(!record.contains("text") && !record.contains("prompt"));
        }
        const auto *features = window->findChild<FeatureSettings *>();
        controller.showSettings();
        controller.showSettings(Controller::SettingsPage::Skills);
        QTest::qWait(250);
        QCOMPARE(window->findChild<FeatureSettings *>(), features);
        QCOMPARE(logs.records().size(), 2);
    }
    void settingsUiDoesNotExposeDdeBrand_data()
    {
        QTest::addColumn<QString>("language");
        QTest::newRow("zh_CN") << QStringLiteral("zh_CN");
        QTest::newRow("en_US") << QStringLiteral("en_US");
    }
    void settingsUiDoesNotExposeDdeBrand()
    {
        QFETCH(QString, language);
        struct TranslatorCleanup {
            QTranslator *translation = nullptr;
            ~TranslatorCleanup()
            {
                if (!translation) return;
                qApp->removeTranslator(translation);
                delete translation;
            }
        } cleanup;
        if (language == QStringLiteral("en_US")) {
            cleanup.translation = new QTranslator;
            QVERIFY(cleanup.translation->load(QStringLiteral(":/i18n/ai-selection_en_US.qm")));
            QVERIFY(qApp->installTranslator(cleanup.translation));
        }

        QSettings settings("internal.ai-selection", "ai-selection-dev");
        settings.clear();
        settings.setValue("capture/enabled", false);
        settings.setValue("ai/mode", "local");
        settings.setValue("local/model", "synthetic-model");
        settings.setValue("ui/language", language);
        settings.sync();

        Controller controller(true);
        controller.showSettings();
        QWidget *window = nullptr;
        for (auto *widget : QApplication::topLevelWidgets()) {
            if (widget->findChild<QPushButton *>("saveSettings")) { window = widget; break; }
        }
        QVERIFY(window);
        auto *navigation = window->findChild<QListWidget *>("settingsNavigation");
        auto *pages = window->findChild<QStackedWidget *>("settingsStack");
        QVERIFY(navigation && pages);
        QCOMPARE(navigation->count(), 5);

        for (int page = 0; page < navigation->count(); ++page) {
            navigation->setCurrentRow(page);
            QTest::qWait(20);
            QCOMPARE(pages->currentIndex(), page);
        }
        QTRY_VERIFY(window->findChild<FeatureSettings *>());

        if (language == QStringLiteral("en_US")) QCOMPARE(navigation->item(3)->text(), "Model configuration");
        else QCOMPARE(navigation->item(3)->text(), QStringLiteral("模型配置"));

        auto widgets = window->findChildren<QWidget *>();
        widgets.prepend(window);
        const QRegularExpression branding(QStringLiteral("\\bDDE\\b|deepin"), QRegularExpression::CaseInsensitiveOption);
        for (auto *widget : widgets) {
            QStringList texts;
            for (const auto *property : {"text", "title", "windowTitle", "plainText", "placeholderText", "toolTip", "accessibleName"})
                texts.append(widget->property(property).toString());
            if (auto *comboBox = qobject_cast<QComboBox *>(widget)) {
                for (int index = 0; index < comboBox->count(); ++index) {
                    for (const auto role : {Qt::DisplayRole, Qt::ToolTipRole, Qt::AccessibleTextRole})
                        texts.append(comboBox->itemData(index, role).toString());
                }
            }
            if (auto *list = qobject_cast<QListWidget *>(widget)) {
                for (int index = 0; index < list->count(); ++index) {
                    for (const auto role : {Qt::DisplayRole, Qt::ToolTipRole, Qt::AccessibleTextRole})
                        texts.append(list->item(index)->data(role).toString());
                }
            }
            for (const auto &text : texts) {
                QVERIFY2(!branding.match(text).hasMatch(),
                    qPrintable(QString("%1 (%2): %3").arg(widget->metaObject()->className(), widget->objectName(), text)));
            }
        }
    }
    void skillsPageInitializationIsDeferredAndLogged()
    {
        QSettings settings("internal.ai-selection", "ai-selection-dev");
        settings.clear();
        settings.setValue("capture/enabled", false);
        settings.setValue("ai/mode", "local");
        settings.sync();
        SettingsLogCapture logs;
        Controller controller(true);
        controller.showSettings();
        QWidget *window = nullptr;
        for (auto *widget : QApplication::topLevelWidgets()) {
            if (widget->findChild<QPushButton *>("saveSettings")) { window = widget; break; }
        }
        QVERIFY(window);
        QVERIFY(!window->findChild<FeatureSettings *>());
        auto *navigation = window->findChild<QListWidget *>("settingsNavigation");
        auto *pages = window->findChild<QStackedWidget *>("settingsStack");
        QVERIFY(navigation && pages);
        QTest::qWait(20);
        QTRY_VERIFY(window->findChild<FeatureSettings *>());
        QCOMPARE(logs.records().size(), 2);
        controller.showSettings(Controller::SettingsPage::Model);
        QCOMPARE(navigation->currentRow(), 3);
        QVERIFY(window->findChild<FeatureSettings *>());
        controller.showSettings();
        QCOMPARE(navigation->currentRow(), 0);
        controller.showSettings(Controller::SettingsPage::Skills);
        QCOMPARE(navigation->currentRow(), 2);
        QCOMPARE(pages->currentIndex(), 2);
        QVERIFY(window->findChild<FeatureSettings *>());
        auto *features = window->findChild<FeatureSettings *>();
        QVERIFY(!features->isEnabled());
        const auto records = logs.records();
        QCOMPARE(records.size(), 2);
        QCOMPARE(records.at(0).value("event").toString(), "settings.skills.init.start");
        QCOMPARE(records.at(1).value("event").toString(), "settings.skills.init.completed");
        QVERIFY(records.at(1).value("elapsed_ms").isDouble());
        QVERIFY(records.at(1).value("elapsed_ms").toDouble() >= 0);
        for (const auto &record : records) {
            QVERIFY(!record.contains("text") && !record.contains("prompt") && !record.contains("widget_count"));
        }
        navigation->setCurrentRow(0);
        navigation->setCurrentRow(2);
        QTest::qWait(20);
        QCOMPARE(window->findChild<FeatureSettings *>(), features);
        QCOMPARE(logs.records().size(), 2);
    }
    void savingBeforeSkillsInitializationInitializesOnce()
    {
        QSettings settings("internal.ai-selection", "ai-selection-dev");
        settings.clear();
        settings.setValue("capture/enabled", false);
        settings.setValue("ai/mode", "local");
        settings.setValue("local/model", "synthetic-model");
        settings.sync();
        SettingsLogCapture logs;
        Controller controller(false);
        controller.showSettings();
        QWidget *window = nullptr;
        for (auto *widget : QApplication::topLevelWidgets()) {
            if (widget->findChild<QPushButton *>("saveSettings")) { window = widget; break; }
        }
        QVERIFY(window);
        QVERIFY(!window->findChild<FeatureSettings *>());
        window->findChild<QLineEdit *>("localModel")->setText("saved-before-skills");
        window->findChild<QPushButton *>("saveSettings")->click();
        auto *features = window->findChild<FeatureSettings *>();
        QVERIFY(features);
        QCOMPARE(settings.value("local/model").toString(), "saved-before-skills");
        QVERIFY(!window->isVisible());
        QCOMPARE(logs.records().size(), 2);
        controller.showSettings(Controller::SettingsPage::Skills);
        controller.showSettings(Controller::SettingsPage::Privacy);
        QTest::qWait(20);
        QCOMPARE(window->findChild<FeatureSettings *>(), features);
        QCOMPARE(logs.records().size(), 2);
    }
    void enteringPrivacyFirstInitializesOnce()
    {
        QSettings settings("internal.ai-selection", "ai-selection-dev");
        settings.clear();
        settings.setValue("capture/enabled", false);
        settings.setValue("ai/mode", "local");
        settings.sync();
        SettingsLogCapture logs;
        Controller controller(true);
        controller.showSettings(Controller::SettingsPage::Privacy);
        QWidget *window = nullptr;
        for (auto *widget : QApplication::topLevelWidgets()) {
            if (widget->findChild<QPushButton *>("saveSettings")) { window = widget; break; }
        }
        QVERIFY(window);
        QCOMPARE(window->findChild<QListWidget *>("settingsNavigation")->currentRow(), 4);
        QVERIFY(!window->findChild<FeatureSettings *>());
        QTRY_VERIFY(window->findChild<FeatureSettings *>());
        auto *features = window->findChild<FeatureSettings *>();
        auto *privacy = window->findChild<QWidget *>("privacySettingsCard");
        QVERIFY(privacy);
        QVERIFY(!privacy->isEnabled());
        QVERIFY(!window->findChild<QWidget *>("skillsPlaceholder"));
        QCOMPARE(logs.records().size(), 2);
        controller.showSettings(Controller::SettingsPage::Skills);
        controller.showSettings(Controller::SettingsPage::Privacy);
        QTest::qWait(20);
        QCOMPARE(window->findChild<FeatureSettings *>(), features);
        QCOMPARE(logs.records().size(), 2);
    }
    void missingModelConfigurationDoesNotForceModelPage()
    {
        QSettings settings("internal.ai-selection", "ai-selection-dev");
        settings.clear();
        settings.setValue("capture/enabled", false);
        settings.setValue("ai/mode", "cloud");
        settings.sync();
        Credentials credentials;
        credentials.save({}, {});
        Controller controller(false);
        controller.showSettings();
        QWidget *window = nullptr;
        for (auto *widget : QApplication::topLevelWidgets()) {
            if (widget->findChild<QPushButton *>("saveSettings")) { window = widget; break; }
        }
        QVERIFY(window);
        auto *navigation = window->findChild<QListWidget *>("settingsNavigation");
        QVERIFY(navigation);
        QTest::qWait(50);
        QCOMPARE(navigation->currentRow(), 0);
        controller.showSettings(Controller::SettingsPage::Model);
        QCOMPARE(navigation->currentRow(), 3);
        controller.showSettings();
        QCOMPARE(navigation->currentRow(), 0);
    }
    void closingOverviewDoesNotInitializeSkills()
    {
        QSettings settings("internal.ai-selection", "ai-selection-dev");
        settings.clear();
        settings.setValue("capture/enabled", false);
        settings.sync();
        Controller controller(true);
        controller.showSettings();
        QWidget *window = nullptr;
        for (auto *widget : QApplication::topLevelWidgets()) {
            if (widget->findChild<QPushButton *>("saveSettings")) { window = widget; break; }
        }
        QVERIFY(window);
        QVERIFY(!window->findChild<FeatureSettings *>());
        window->findChild<QPushButton *>("cancelSettings")->click();
        QVERIFY(!window->findChild<FeatureSettings *>());
        QVERIFY(!window->isVisible());
    }
    void buttonVisualStates_data()
    {
        QTest::addColumn<bool>("dark");
        QTest::newRow("light") << false;
        QTest::newRow("dark") << true;
    }
    void buttonVisualStates()
    {
        QFETCH(bool, dark);
        const auto originalPalette = qApp->palette();
        const auto restorePalette = qScopeGuard([originalPalette] { qApp->setPalette(originalPalette); });
        if (dark) {
            auto palette = originalPalette;
            palette.setColor(QPalette::Window, QColor("#22242a"));
            palette.setColor(QPalette::Button, QColor("#353842"));
            palette.setColor(QPalette::ButtonText, QColor("#e8e9ef"));
            palette.setColor(QPalette::Light, QColor("#454955"));
            palette.setColor(QPalette::Mid, QColor("#292c34"));
            qApp->setPalette(palette);
        }
        QSettings settings("internal.ai-selection", "ai-selection-dev");
        settings.clear();
        settings.setValue("capture/enabled", false);
        settings.sync();
        Controller controller(false);
        controller.showSettings();
        QWidget *window = nullptr;
        for (auto *widget : QApplication::topLevelWidgets()) {
            if (widget->findChild<QPushButton *>("saveSettings")) { window = widget; break; }
        }
        QVERIFY(window);
        for (const auto *name : {"cancelSettings", "applySettings", "saveSettings"}) {
            auto *button = window->findChild<QPushButton *>(name);
            QVERIFY(button && button->isEnabled());
            button->setFocusPolicy(Qt::NoFocus);
            QSignalSpy clicked(button, &QPushButton::clicked);
            QTest::mouseMove(window, QPoint(10, 100));
            QTRY_VERIFY(!button->underMouse());
            const auto normal = button->grab().toImage();
            QTest::mouseMove(button, button->rect().center());
            QTRY_VERIFY(button->underMouse());
            const auto hovered = button->grab().toImage();
            QVERIFY2(normal != hovered, name);
            QTest::mousePress(button, Qt::LeftButton, {}, button->rect().center());
            QVERIFY(button->isDown());
            const auto pressed = button->grab().toImage();
            QVERIFY2(hovered != pressed, name);
            if (button->objectName() != "saveSettings")
                QCOMPARE(pressed.pixelColor(pressed.width() / 2, pressed.height() - 7).rgb(),
                    button->palette().color(QPalette::Highlight).rgb());
            QTest::mouseRelease(button, Qt::LeftButton, {}, QPoint(-10, -10));
            QCOMPARE(clicked.size(), 0);
            QVERIFY(window->isVisible());
            button->setEnabled(false);
            QTest::mouseMove(window, QPoint(10, 100));
            QTRY_VERIFY(!button->underMouse());
            const auto disabled = button->grab().toImage();
            QTest::mouseMove(button, button->rect().center());
            QTRY_VERIFY(button->underMouse());
            QVERIFY2(normal != disabled, name);
            QCOMPARE(button->grab().toImage(), disabled);
            QTest::mouseClick(button, Qt::LeftButton);
            QCOMPARE(clicked.size(), 0);
        }
    }
    void navigationAndDraftActions()
    {
        QSettings settings("internal.ai-selection", "ai-selection-dev");
        settings.clear();
        settings.setValue("capture/enabled", false);
        settings.setValue("ai/mode", "local");
        settings.setValue("local/model", "synthetic-model");
        settings.setValue("hidden/executables", QStringList{"/synthetic/editor"});
        settings.sync();
        Controller controller(false);
        controller.showSettings();
        QWidget *window = nullptr;
        for (auto *widget : QApplication::topLevelWidgets()) {
            if (widget->findChild<QPushButton *>("saveModelConfig")) { window = widget; break; }
        }
        QVERIFY(window);
        auto *navigation = window->findChild<QListWidget *>("settingsNavigation");
        auto *pages = window->findChild<QStackedWidget *>("settingsStack");
        auto *apply = window->findChild<QPushButton *>("applySettings");
        auto *save = window->findChild<QPushButton *>("saveSettings");
        auto *cancel = window->findChild<QPushButton *>("cancelSettings");
        QVERIFY(navigation && pages && apply && save && cancel);
        const auto settingsRoot = window->findChild<QWidget *>("settingsRoot");
        QVERIFY(settingsRoot);
        QVERIFY(settingsRoot->styleSheet().contains("QPushButton:hover"));
        QVERIFY(settingsRoot->styleSheet().contains("QPushButton:pressed"));
        QVERIFY(settingsRoot->styleSheet().contains("QPushButton:disabled"));
        QVERIFY(save->styleSheet().contains("QPushButton:hover"));
        QVERIFY(save->styleSheet().contains("QPushButton:pressed"));
        QVERIFY(save->styleSheet().contains("QPushButton:disabled"));
        QCOMPARE(navigation->count(), 5);
        controller.showSettings(Controller::SettingsPage::Skills);
        QTRY_VERIFY(window->findChild<FeatureSettings *>());
        navigation->setCurrentRow(3);
        QCOMPARE(pages->currentIndex(), 3);
        auto *model = window->findChild<QLineEdit *>("localModel");
        auto *enabled = window->findChild<QCheckBox *>("captureEnabled");
        auto *language = window->findChild<QComboBox *>("interfaceLanguage");
        auto *prompt = window->findChild<QPlainTextEdit *>("promptTemplate");
        auto *hidden = window->findChild<QListWidget *>("hiddenApplications");
        auto *restore = window->findChild<QPushButton *>("restoreHiddenApplication");
        QVERIFY(model);
        QVERIFY(enabled && language && prompt);
        QVERIFY(hidden && restore);
        model->setText("discarded-draft");
        enabled->setChecked(true);
        language->setCurrentIndex(2);
        prompt->setPlainText("discarded synthetic template");
        hidden->setCurrentRow(0);
        restore->click();
        QVERIFY(!settings.value("hidden/executables").toStringList().isEmpty());
        QCOMPARE(settings.value("capture/enabled").toBool(), false);
        cancel->click();
        QVERIFY(!window->isVisible());
        QCOMPARE(settings.value("local/model").toString(), "synthetic-model");
        controller.showSettings();
        QCOMPARE(model->text(), "synthetic-model");
        QVERIFY(!enabled->isChecked());
        QVERIFY(prompt->toPlainText() != "discarded synthetic template");
        QVERIFY(language->currentData().toString() != "en_US");
        QCOMPARE(hidden->count(), 1);
        model->setText("applied-model");
        prompt->setPlainText("applied synthetic template");
        hidden->setCurrentRow(0);
        restore->click();
        apply->click();
        settings.sync();
        QCOMPARE(settings.value("local/model").toString(), "applied-model");
        QCOMPARE(FeaturePreferences::load(settings).templates.value("解释"), "applied synthetic template");
        QVERIFY(settings.value("hidden/executables").toStringList().isEmpty());
        QVERIFY(window->isVisible());
        model->setText("saved-model");
        save->click();
        settings.sync();
        QCOMPARE(settings.value("local/model").toString(), "saved-model");
        QVERIFY(!window->isVisible());
    }
    void modelCredentialFeedbackDoesNotExposeStorage_data()
    {
        QTest::addColumn<QString>("language");
        QTest::newRow("zh_CN") << QStringLiteral("zh_CN");
        QTest::newRow("en_US") << QStringLiteral("en_US");
    }
    void modelCredentialFeedbackDoesNotExposeStorage()
    {
        QFETCH(QString, language);
        QTranslator translator;
        if (language == "en_US") {
            QVERIFY(translator.load(QStringLiteral(":/i18n/ai-selection_en_US.qm")));
            QVERIFY(qApp->installTranslator(&translator));
        }
        const auto cleanup = qScopeGuard([&] { qApp->removeTranslator(&translator); });
        const bool english = language == "en_US";
        QSettings settings("internal.ai-selection", "ai-selection-dev");
        settings.clear();
        settings.setValue("capture/enabled", false);
        settings.setValue("ai/mode", "cloud");
        settings.setValue("cloud/endpoint", "https://fixture.invalid/v1/responses");
        settings.setValue("cloud/model", "synthetic-model");
        settings.sync();
        Credentials credentials;
        QVERIFY(credentials.path().startsWith(qEnvironmentVariable("XDG_CONFIG_HOME") + '/'));
        credentials.save({}, {});
        QSignalSpy saved(&credentials, &Credentials::saved);
        credentials.save("synthetic-saved-fixture", "https://fixture.invalid/v1/responses");
        QCOMPARE(saved.size(), 1);
        QVERIFY(saved.first().first().toBool());
        Controller controller(false);
        controller.showSettings(Controller::SettingsPage::Model);
        QWidget *window = nullptr;
        for (auto *widget : QApplication::topLevelWidgets()) {
            if (widget->findChild<QPushButton *>("saveModelConfig")) { window = widget; break; }
        }
        QVERIFY(window);
        auto *pages = window->findChild<QStackedWidget *>("settingsStack");
        auto *input = window->findChild<QLineEdit *>("apiKeyInput");
        auto *keyStatus = window->findChild<QLabel *>("apiKeyStatus");
        auto *modelStatus = window->findChild<QLabel *>("modelStatus");
        auto *save = window->findChild<QPushButton *>("saveModelConfig");
        auto *remove = window->findChild<QPushButton *>("deleteSavedKey");
        auto *visibility = window->findChild<QPushButton *>("toggleApiKeyVisibility");
        QVERIFY(pages && input && keyStatus && modelStatus && save && remove && visibility);
        QCOMPARE(pages->currentIndex(), 3);
        QTRY_VERIFY(!keyStatus->text().contains(english ? QStringLiteral("Loading") : QStringLiteral("正在读取")));
        QCOMPARE(keyStatus->text(), english ? QStringLiteral("API key loaded. Leave the field empty to keep the saved key.")
            : QStringLiteral("已读取 API Key 配置；输入框留空保持原 Key 不变。"));
        QCOMPARE(input->echoMode(), QLineEdit::Password);
        QVERIFY(input->text().isEmpty());
        const QRegularExpression implementation(QStringLiteral("JSON|密钥环|keyring|Secret\\s+Service|libsecret"),
            QRegularExpression::CaseInsensitiveOption);
        auto pageText = [&] {
            QStringList text;
            for (auto *widget : pages->currentWidget()->findChildren<QWidget *>()) {
                if (auto *field = qobject_cast<QLineEdit *>(widget)) text << field->displayText() << field->placeholderText();
                else text << widget->property("text").toString();
                text << widget->toolTip() << widget->accessibleName() << widget->accessibleDescription();
            }
            return text.join('\n');
        };
        QVERIFY(!pageText().contains(implementation));
        QVERIFY(!pageText().contains("synthetic-saved-fixture"));
        auto *notice = window->findChild<QLabel *>("credentialNotice");
        QVERIFY(notice);
        QCOMPARE(notice->text(), english
            ? QStringLiteral("API keys are hidden by default. Click Show to view your input or the saved key. Leave the field empty to keep the saved key.")
            : QStringLiteral("API Key 默认隐藏；点击“显示”可查看输入内容或已保存的 Key。留空可保持原 Key 不变。"));
        credentials.save({}, {});
        QVERIFY(QDir().mkpath(credentials.path()));
        const auto removeFixture = qScopeGuard([&] { QDir().rmdir(credentials.path()); });
        input->setText("synthetic-ui-fixture");
        visibility->setFocus();
        QTest::keyClick(visibility, Qt::Key_Space);
        QCOMPARE(input->echoMode(), QLineEdit::Normal);
        save->click();
        QCOMPARE(input->echoMode(), QLineEdit::Password);
        QCOMPARE(keyStatus->text(), english
            ? QStringLiteral("Failed to save or delete the API key. Your input is kept. Please try again.")
            : QStringLiteral("API Key 保存或删除失败；输入框已保留，请重试。"));
        QCOMPARE(modelStatus->text(), english ? QStringLiteral("Save failed. The new model configuration was not enabled.")
            : QStringLiteral("保存失败，未启用新模型配置。"));
        QCOMPARE(input->text(), "synthetic-ui-fixture");
        QVERIFY(window->isVisible());
        QVERIFY(save->isEnabled());
        QVERIFY(!pageText().contains(implementation));
        QVERIFY(!pageText().contains("synthetic-ui-fixture"));
        QVERIFY(QDir().rmdir(credentials.path()));
        visibility->click();
        QCOMPARE(input->echoMode(), QLineEdit::Normal);
        save->click();
        QCOMPARE(input->echoMode(), QLineEdit::Password);
        QCOMPARE(keyStatus->text(), english ? QStringLiteral("API key saved.") : QStringLiteral("API Key 已保存。"));
        QCOMPARE(modelStatus->text(), english ? QStringLiteral("Model configuration saved. You can now select text.")
            : QStringLiteral("模型配置已保存，可以开始划词。"));
        QVERIFY(input->text().isEmpty());
        QVERIFY(!pageText().contains(implementation));
        QVERIFY(!pageText().contains("synthetic-ui-fixture"));
        visibility->click();
        QVERIFY(input->text() == QStringLiteral("synthetic-ui-fixture"));
        remove->click();
        QCOMPARE(input->echoMode(), QLineEdit::Password);
        QCOMPARE(keyStatus->text(), english ? QStringLiteral("API key deleted.") : QStringLiteral("API Key 已删除。"));
        QCOMPARE(modelStatus->text(), english ? QStringLiteral("API key deleted. Cloud models are unavailable.")
            : QStringLiteral("已删除 API Key；云端暂不可用。"));
        QVERIFY(settings.value("cloud/bundledDisabled").toBool());
        QVERIFY(input->text().isEmpty());
        QVERIFY(!pageText().contains(implementation));
    }
    void credentialReadFailureDoesNotExposeStorage_data()
    {
        modelCredentialFeedbackDoesNotExposeStorage_data();
    }
    void credentialReadFailureDoesNotExposeStorage()
    {
        QFETCH(QString, language);
        QTranslator translator;
        if (language == "en_US") {
            QVERIFY(translator.load(QStringLiteral(":/i18n/ai-selection_en_US.qm")));
            QVERIFY(qApp->installTranslator(&translator));
        }
        const auto cleanup = qScopeGuard([&] { qApp->removeTranslator(&translator); });
        QSettings settings("internal.ai-selection", "ai-selection-dev");
        settings.clear();
        settings.setValue("capture/enabled", false);
        settings.setValue("cloud/endpoint", "https://fixture.invalid/v1/responses");
        settings.sync();
        Credentials credentials;
        QVERIFY(credentials.path().startsWith(qEnvironmentVariable("XDG_CONFIG_HOME") + '/'));
        credentials.save({}, {});
        QVERIFY(QDir().mkpath(credentials.path()));
        const auto removeFixture = qScopeGuard([&] { QDir().rmdir(credentials.path()); });
        Controller controller(false);
        QLabel *keyStatus = nullptr;
        for (auto *widget : QApplication::topLevelWidgets()) {
            if ((keyStatus = widget->findChild<QLabel *>("apiKeyStatus"))) break;
        }
        QVERIFY(keyStatus);
        QTRY_VERIFY(!keyStatus->text().contains(language == "en_US" ? QStringLiteral("Loading") : QStringLiteral("正在读取")));
        QCOMPARE(keyStatus->text(), language == "en_US"
            ? QStringLiteral("Failed to load API key configuration. Enter and save it again.")
            : QStringLiteral("API Key 配置读取失败；请重新填写并保存。"));
    }
    void failedSaveKeepsDraftAndWindow()
    {
        QSettings settings("internal.ai-selection", "ai-selection-dev");
        settings.clear();
        settings.setValue("capture/enabled", false);
        settings.sync();
        Controller controller(false);
        controller.showSettings();
        QWidget *window = nullptr;
        for (auto *widget : QApplication::topLevelWidgets()) {
            if (widget->findChild<QPushButton *>("saveSettings")) { window = widget; break; }
        }
        QVERIFY(window);
        controller.showSettings(Controller::SettingsPage::Skills);
        QTRY_VERIFY(window->findChild<FeatureSettings *>());
        auto *save = window->findChild<QPushButton *>("saveSettings");
        auto *prompt = window->findChild<QPlainTextEdit *>("promptTemplate");
        auto *navigation = window->findChild<QListWidget *>("settingsNavigation");
        auto *input = window->findChild<QLineEdit *>("apiKeyInput");
        auto *endpoint = window->findChild<QLineEdit *>("cloudEndpoint");
        prompt->setPlainText(QString(4001, 'x'));
        save->click();
        QVERIFY(window->isVisible());
        QCOMPARE(navigation->currentRow(), 2);
        QVERIFY(FeaturePreferences::load(settings).templates.isEmpty());
        prompt->setPlainText("synthetic valid draft");
        endpoint->setText("http://fixture.invalid/responses");
        save->click();
        QVERIFY(window->isVisible());
        QCOMPARE(navigation->currentRow(), 3);
        QVERIFY(FeaturePreferences::load(settings).templates.isEmpty());
        endpoint->setText("https://fixture.invalid/responses");
        input->setText("synthetic-ui-fixture");
        Credentials credentials;
        QVERIFY(QDir().mkpath(credentials.path()));
        QDir credentialsDirectory(credentials.path());
        QVERIFY(credentialsDirectory.cdUp());
        QVERIFY(QFile::setPermissions(credentialsDirectory.absolutePath(),
            QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));
        save->click();
        QVERIFY(window->isVisible());
        QCOMPARE(input->text(), "synthetic-ui-fixture");
        QVERIFY(window->findChild<QLabel *>("settingsFeedback")->text().contains(QStringLiteral("失败")));
        QVERIFY(QDir().rmdir(credentials.path()));
        save->click();
        QVERIFY(!window->isVisible());
        QCOMPARE(FeaturePreferences::load(settings).templates.value("解释"), "synthetic valid draft");
        credentials.save({}, {});
    }
    void unchangedCredentialSurvivesSettingsFailure()
    {
        QSettings settings("internal.ai-selection", "ai-selection-dev");
        settings.clear();
        settings.setValue("capture/enabled", false);
        settings.setValue("ai/mode", "cloud");
        settings.setValue("cloud/endpoint", "https://fixture.invalid/v1/responses");
        settings.setValue("cloud/model", "synthetic-model");
        settings.sync();
        Credentials credentials;
        credentials.save("synthetic-ui-fixture", "https://fixture.invalid/v1/responses");
        Controller controller(false);
        controller.showSettings();
        QTest::qWait(80);
        QWidget *window = nullptr;
        for (auto *widget : QApplication::topLevelWidgets()) {
            if (widget->findChild<QPushButton *>("saveModelConfig")) { window = widget; break; }
        }
        QVERIFY(window);
        QTRY_VERIFY(window->findChild<QLabel *>("apiKeyStatus")->text().contains(QStringLiteral("已读取")));
        const auto path = settings.fileName();
        QVERIFY(QFile::rename(path, path + ".synthetic-backup"));
        QVERIFY(QDir().mkdir(path));
        window->findChild<QPushButton *>("saveModelConfig")->click();
        QVERIFY(window->isVisible());
        QVERIFY(window->findChild<QLabel *>("settingsFeedback")->text().contains(QStringLiteral("原有凭据未变更")));
        QVERIFY(QDir().rmdir(path));
        QVERIFY(QFile::rename(path + ".synthetic-backup", path));
        settings.sync();
        window->findChild<QPushButton *>("testSavedCloudConfig")->click();
        QVERIFY(!window->findChild<QLabel *>("modelStatus")->text().contains(QStringLiteral("请先填写并保存")));
        credentials.save({}, {});
    }
    void credentialPartialSaveKeepsWarning()
    {
        QSettings settings("internal.ai-selection", "ai-selection-dev");
        settings.clear();
        settings.setValue("capture/enabled", false);
        settings.setValue("ai/mode", "local");
        settings.setValue("local/model", "initial-model");
        settings.sync();
        Controller controller(false);
        controller.showSettings();
        QTest::qWait(40);
        QWidget *window = nullptr;
        for (auto *widget : QApplication::topLevelWidgets()) {
            if (widget->findChild<QPushButton *>("saveModelConfig")) { window = widget; break; }
        }
        QVERIFY(window);
        const auto path = settings.fileName();
        QVERIFY(QFile::rename(path, path + ".synthetic-backup"));
        QVERIFY(QDir().mkdir(path));
        window->findChild<QLineEdit *>("apiKeyInput")->setText("synthetic-ui-fixture");
        window->findChild<QLineEdit *>("cloudEndpoint")->setText("https://fixture.invalid/v1/responses");
        window->findChild<QPushButton *>("saveModelConfig")->click();
        QVERIFY(window->isVisible());
        QVERIFY(window->findChild<QLabel *>("settingsFeedback")->text().contains(QStringLiteral("凭据或部分配置可能已保存")));
        QVERIFY(QDir().rmdir(path));
        QVERIFY(QFile::rename(path + ".synthetic-backup", path));
        settings.sync();
        window->findChild<QComboBox *>("modelMode")->setCurrentIndex(0);
        window->findChild<QLineEdit *>("cloudModel")->setText("synthetic-model");
        window->findChild<QPushButton *>("saveModelConfig")->click();
        window->findChild<QPushButton *>("testSavedCloudConfig")->click();
        QVERIFY(!window->findChild<QLabel *>("modelStatus")->text().contains(QStringLiteral("请先填写并保存")));
        Credentials credentials;
        credentials.save({}, {});
    }
    void visualLayout_data()
    {
        QTest::addColumn<QString>("language");
        QTest::addColumn<bool>("dark");
        QTest::newRow("zh-light") << QString("zh_CN") << false;
        QTest::newRow("en-light") << QString("en_US") << false;
        QTest::newRow("zh-dark") << QString("zh_CN") << true;
        QTest::newRow("en-dark") << QString("en_US") << true;
    }
    void settingsWriteFailureRestoresBaseline()
    {
        QSettings settings("internal.ai-selection", "ai-selection-dev");
        settings.clear();
        settings.setValue("capture/enabled", false);
        settings.setValue("ai/mode", "local");
        settings.setValue("local/model", "committed-model");
        settings.sync();
        Controller controller(false);
        controller.showSettings();
        QWidget *window = nullptr;
        for (auto *widget : QApplication::topLevelWidgets()) {
            if (widget->findChild<QPushButton *>("saveSettings")) { window = widget; break; }
        }
        QVERIFY(window);
        auto *model = window->findChild<QLineEdit *>("localModel");
        QVERIFY(model);
        const auto path = settings.fileName();
        QVERIFY(QFile::rename(path, path + ".synthetic-backup"));
        QVERIFY(QDir().mkdir(path));
        model->setText("rejected-draft-model");
        window->findChild<QPushButton *>("saveSettings")->click();
        QVERIFY(window->isVisible());
        QCOMPARE(model->text(), "rejected-draft-model");
        QCOMPARE(settings.value("local/model").toString(), "committed-model");
        QVERIFY(window->findChild<QLabel *>("settingsFeedback")->text().contains(QStringLiteral("失败")));
        window->findChild<QPushButton *>("cancelSettings")->click();
        QCOMPARE(model->text(), "committed-model");
        QVERIFY(QDir().rmdir(path));
        QVERIFY(QFile::rename(path + ".synthetic-backup", path));
        controller.showSettings();
        model->setText("recovered-model");
        window->findChild<QPushButton *>("saveSettings")->click();
        QVERIFY(!window->isVisible());
        QCOMPARE(settings.value("local/model").toString(), "recovered-model");
        controller.showSettings();
        auto *prompt = window->findChild<QPlainTextEdit *>("promptTemplate");
        auto *saveFeatures = window->findChild<QPushButton *>("saveFeatureSettings");
        QVERIFY(prompt && saveFeatures);
        prompt->setPlainText("rejected-feature-draft");
        QVERIFY(QFile::rename(path, path + ".synthetic-backup"));
        QVERIFY(QDir().mkdir(path));
        saveFeatures->click();
        QVERIFY(window->findChild<QLabel *>("settingsFeedback")->text().contains(QStringLiteral("失败")));
        QVERIFY(!FeaturePreferences::load(settings).templates.values().contains("rejected-feature-draft"));
        window->findChild<QPushButton *>("cancelSettings")->click();
        QVERIFY(QDir().rmdir(path));
        QVERIFY(QFile::rename(path + ".synthetic-backup", path));
        settings.sync();
        QSettings reopened(settings.fileName(), settings.format());
        QVERIFY(!FeaturePreferences::load(reopened).templates.values().contains("rejected-feature-draft"));
        controller.showSettings();
        prompt->setPlainText("recovered-feature-template");
        saveFeatures->click();
        QCOMPARE(FeaturePreferences::load(settings).templates.value("解释"), "recovered-feature-template");
    }
    void autostartFailureReportsPartialSave()
    {
        QSettings settings("internal.ai-selection", "ai-selection-dev");
        settings.clear();
        settings.setValue("capture/enabled", false);
        settings.setValue("ai/mode", "local");
        settings.setValue("local/model", "initial-model");
        settings.sync();
        Controller controller(false);
        controller.showSettings();
        QWidget *window = nullptr;
        for (auto *widget : QApplication::topLevelWidgets()) {
            if (widget->findChild<QPushButton *>("saveSettings")) { window = widget; break; }
        }
        QVERIFY(window);
        auto *autostart = window->findChild<QCheckBox *>("autostartEnabled");
        QVERIFY(autostart);
        const auto path = qEnvironmentVariable("XDG_CONFIG_HOME") + "/autostart/ai-selection.desktop";
        QVERIFY(QDir().mkpath(path));
        autostart->setChecked(false);
        window->findChild<QLineEdit *>("localModel")->setText("partially-saved-model");
        window->findChild<QPushButton *>("saveSettings")->click();
        QVERIFY(window->isVisible());
        QCOMPARE(settings.value("local/model").toString(), "partially-saved-model");
        QVERIFY(window->findChild<QLabel *>("settingsFeedback")->text().contains(QStringLiteral("自启动")));
        QVERIFY(QDir().rmdir(path));
        window->findChild<QPushButton *>("saveSettings")->click();
        QVERIFY(!window->isVisible());
        QVERIFY(QFile::remove(path));
    }
    void visualLayout()
    {
        QFETCH(QString, language);
        QFETCH(bool, dark);
        struct TranslatorCleanup {
            QTranslator *translation = nullptr;
            ~TranslatorCleanup()
            {
                if (translation) {
                    qApp->removeTranslator(translation);
                    delete translation;
                }
            }
        } cleanup;
        if (language == "en_US") {
            cleanup.translation = new QTranslator(qApp);
            QVERIFY(cleanup.translation->load(":/i18n/ai-selection_en_US.qm"));
            qApp->installTranslator(cleanup.translation);
        }
        const auto originalPalette = qApp->palette();
        const auto restorePalette = qScopeGuard([originalPalette] { qApp->setPalette(originalPalette); });
        if (dark) {
            auto palette = originalPalette;
            palette.setColor(QPalette::Window, QColor("#22242a"));
            palette.setColor(QPalette::Base, QColor("#2b2d35"));
            palette.setColor(QPalette::AlternateBase, QColor("#292b32"));
            palette.setColor(QPalette::WindowText, QColor("#e8e9ef"));
            palette.setColor(QPalette::Text, QColor("#e8e9ef"));
            palette.setColor(QPalette::Button, QColor("#353842"));
            palette.setColor(QPalette::ButtonText, QColor("#e8e9ef"));
            qApp->setPalette(palette);
        }
        QSettings settings("internal.ai-selection", "ai-selection-dev");
        settings.clear();
        settings.setValue("capture/enabled", false);
        settings.setValue("ai/mode", "local");
        settings.setValue("local/model", "synthetic-model");
        settings.setValue("hidden/executables", QStringList{"/synthetic/editor"});
        settings.sync();
        {
            Controller controller(false);
            controller.showSettings();
            QWidget *window = nullptr;
            for (auto *widget : QApplication::topLevelWidgets()) {
                if (widget->findChild<QPushButton *>("saveSettings")) { window = widget; break; }
            }
            QVERIFY(window);
            auto *navigation = window->findChild<QListWidget *>("settingsNavigation");
            auto *footer = window->findChild<QWidget *>("settingsFooter");
            auto *stack = window->findChild<QStackedWidget *>("settingsStack");
            QVERIFY(navigation && footer && stack);
            if (language == "en_US") QCOMPARE(navigation->item(3)->text(), "Model configuration");
            for (int row = 0; row < navigation->count(); ++row)
                QVERIFY(navigation->item(row)->sizeHint().height() >= 40);
            for (const QSize size : {QSize(880, 640), QSize(700, 500)}) {
                window->resize(size);
                for (int page = 0; page < navigation->count(); ++page) {
                    navigation->setCurrentRow(page);
                    if (page == int(Controller::SettingsPage::Model))
                        window->findChild<QComboBox *>("modelMode")->setCurrentIndex(0);
                    QTest::qWait(30);
                    QCOMPARE(stack->currentIndex(), page);
                    QVERIFY(window->rect().contains(QRect(footer->mapTo(window, QPoint()), footer->size())));
                    auto *scroll = qobject_cast<QScrollArea *>(stack->currentWidget());
                    QVERIFY(scroll && scroll->widgetResizable());
                    if (page == int(Controller::SettingsPage::Model)) {
                        auto *input = window->findChild<QLineEdit *>("apiKeyInput");
                        auto *visibility = window->findChild<QPushButton *>("toggleApiKeyVisibility");
                        QVERIFY(input && visibility && input->isVisible() && visibility->isVisible());
                        QVERIFY(input->width() >= 120);
                        QVERIFY(visibility->width() >= visibility->fontMetrics().horizontalAdvance(visibility->text()) + 16);
                        QVERIFY(visibility->height() >= visibility->fontMetrics().height() + 4);
                        QVERIFY(!input->geometry().intersects(visibility->geometry()));
                        QVERIFY(input->parentWidget()->rect().contains(input->geometry()));
                        QVERIFY(visibility->parentWidget()->rect().contains(visibility->geometry()));
                    }
                    const auto directory = qEnvironmentVariable("AI_SELECTION_SETTINGS_SCREENSHOTS");
                    if (!directory.isEmpty() && size.width() == 880) {
                        QVERIFY(QDir().mkpath(directory));
                        QVERIFY(window->grab().save(directory + QString("/%1-%2.png").arg(QTest::currentDataTag()).arg(page)));
                    }
                }
            }
        }
    }
    void saveAndTestFeedback()
    {
        QVERIFY(qEnvironmentVariable("AI_SELECTION_SYNTHETIC_SESSION") == "1");
        QSettings settings("internal.ai-selection", "ai-selection-dev");
        settings.clear();
        settings.setValue("capture/enabled", false);
        settings.sync();
        Controller controller(false);
        controller.showSettings();
        QWidget *window = nullptr;
        for (auto *widget : QApplication::topLevelWidgets()) {
            if (widget->findChild<QPushButton *>("saveModelConfig")) { window = widget; break; }
        }
        QVERIFY(window);
        auto *input = window->findChild<QLineEdit *>("apiKeyInput");
        auto *endpoint = window->findChild<QLineEdit *>("cloudEndpoint");
        auto *model = window->findChild<QLineEdit *>("cloudModel");
        auto *status = window->findChild<QLabel *>("modelStatus");
        auto *save = window->findChild<QPushButton *>("saveModelConfig");
        auto *test = window->findChild<QPushButton *>("testSavedCloudConfig");
        QVERIFY(input && endpoint && model && status && save && test);
        QCOMPARE(input->echoMode(), QLineEdit::Password);
        QVERIFY(window->findChild<QScrollArea *>());
        auto *keyStatus = window->findChild<QLabel *>("apiKeyStatus");
        QVERIFY(keyStatus);
        QTRY_VERIFY_WITH_TIMEOUT(!keyStatus->text().contains(QStringLiteral("正在读取")), 6000);
        test->click();
        QVERIFY2(status->text().contains(QStringLiteral("请先填写并保存")), qPrintable(status->text()));
        input->setText("synthetic-ui-fixture");
        test->click();
        QVERIFY(status->text().contains(QStringLiteral("未保存")));
        endpoint->setText("http://invalid-fixture/responses");
        save->click();
        QVERIFY(status->text().contains("ENDPOINT_HTTPS_REQUIRED"));
        QVERIFY(!input->text().isEmpty());
        endpoint->setText("https://fixture.invalid/v1");
        save->click();
        QVERIFY(status->text().contains("ENDPOINT_RESPONSES_REQUIRED"));
        QVERIFY(!input->text().isEmpty());
        endpoint->setText("https://fixture.invalid/v1/responses?fixture=1");
        save->click();
        QVERIFY(status->text().contains("ENDPOINT_QUERY_FORBIDDEN"));
        QVERIFY(!input->text().isEmpty());
        endpoint->setText("https://fixture.invalid/v1/responses");
        model->clear();
        save->click();
        QVERIFY(status->text().contains("MODEL_EMPTY"));
        QVERIFY(!input->text().isEmpty());
        model->setText("fixture-model");
        save->click();
        QVERIFY(status->text().contains(QStringLiteral("模型配置已保存")));
        QVERIFY(input->text().isEmpty());
        QVERIFY(save->isEnabled());
        Credentials credentials;
        QSignalSpy loaded(&credentials, &Credentials::loaded);
        credentials.load("https://fixture.invalid/v1/responses");
        QVERIFY(loaded.first().at(1).toBool());
        QVERIFY(loaded.first().first().toString() == "synthetic-ui-fixture");
        endpoint->setText("https://other-fixture.invalid/v1/responses");
        input->setText("   ");
        save->click();
        QVERIFY(status->text().contains(QStringLiteral("已改变")));
        QCOMPARE(settings.value("cloud/endpoint").toString(), "https://fixture.invalid/v1/responses");
        input->clear();
        settings.setValue("cloud/endpoint", "http://invalid-fixture/responses");
        settings.sync();
        test->click();
        QVERIFY(status->text().contains(QStringLiteral("测试失败")));
        QVERIFY(status->text().contains("CONFIG_INVALID"));
        credentials.save({}, {});
        QVERIFY(!QFile::exists(credentials.path()));
    }
};
int main(int argc, char **argv)
{
    if (qEnvironmentVariable("AI_SELECTION_SYNTHETIC_SESSION") != "1"
        || !qEnvironmentVariable("XDG_CONFIG_HOME").startsWith(QDir::tempPath() + '/')) return 2;
    Selection::configureHighDpi();
    Dtk::Widget::DApplication application(argc, argv);
    Log::setLevel(Log::Level::Debug);
    SettingsFeedbackTests tests;
    return QTest::qExec(&tests, argc, argv);
}
#include "settings_feedback_tests.moc"
