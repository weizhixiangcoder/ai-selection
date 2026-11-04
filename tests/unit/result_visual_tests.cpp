#include "ui/resultpanel.h"
#include "ui/applicationinit.h"
#include "ui/selectionanchor.h"
#include "ui/selectionmenu.h"
#include <DMainWindow>
#include <DTitlebar>
#include <DPlatformWindowHandle>
#include <DWindowManagerHelper>
#include <QAbstractItemView>
#include <QApplication>
#include <QBoxLayout>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QProcess>
#include <QPainter>
#include <QStyleOptionButton>
#include <QScreen>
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
    void dropdownsOpenAndSelectWithNativeMouse_data()
    {
        QTest::addColumn<QString>("control");
        QTest::addColumn<QString>("initialSkill");
        QTest::addColumn<QString>("choice");
        QTest::addColumn<bool>("arrow");
        QTest::addColumn<bool>("english");
        QTest::addColumn<bool>("dark");
        for (const bool english : {false, true})
            for (const bool dark : {false, true})
                for (const bool arrow : {false, true}) {
                    const auto suffix = QString("-%1-%2-%3").arg(english ? "en" : "zh")
                        .arg(dark ? "dark" : "light").arg(arrow ? "arrow" : "text");
                    QTest::newRow(qPrintable(QString("skill") + suffix))
                        << QString("resultSkill") << QStringLiteral("翻译") << QStringLiteral("扩写") << arrow << english << dark;
                    QTest::newRow(qPrintable(QString("target") + suffix))
                        << QString("resultTranslationTarget") << QStringLiteral("翻译") << QString("en_US") << arrow << english << dark;
                    QTest::newRow(qPrintable(QString("tone") + suffix))
                        << QString("resultPolishTone") << QStringLiteral("润色") << QString("formal") << arrow << english << dark;
                    QTest::newRow(qPrintable(QString("source") + suffix))
                        << QString("resultSourceLanguage") << QStringLiteral("翻译") << QString("auto") << arrow << english << dark;
                }
    }
    void dropdownsOpenAndSelectWithNativeMouse()
    {
        if (!qApp->platformName().contains("xcb") || qEnvironmentVariable("AI_SELECTION_SYNTHETIC_SESSION") != "1")
            QSKIP("Native mouse regression requires an explicitly isolated synthetic X11 session");
        QFETCH(QString, control);
        QFETCH(QString, initialSkill);
        QFETCH(QString, choice);
        QFETCH(bool, arrow);
        QFETCH(bool, english);
        QFETCH(bool, dark);
        QTranslator translation;
        QVERIFY(loadInterfaceTranslations(*qApp, "zh_CN"));
        QVERIFY(translation.load(":/i18n/ai-selection_en_US.qm"));
        if (english) qApp->installTranslator(&translation);
        ResultPanel panel(initialSkill, "Synthetic dropdown source");
        auto palette = panel.palette();
        palette.setColor(QPalette::Base, QColor(dark ? "#20232b" : "#ffffff"));
        palette.setColor(QPalette::Text, QColor(dark ? "#f2f4ff" : "#202534"));
        panel.setPalette(palette);
        panel.finish("Synthetic UI fixture, not a model response", "UI fixture ready");
        panel.show();
        QVERIFY(QTest::qWaitForWindowExposed(&panel));
        panel.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&panel));
        QTest::qWait(250);
        auto *combo = panel.findChild<QComboBox *>(control);
        QVERIFY2(combo, qPrintable(control + " must be an interactive dropdown"));
        QVERIFY(combo->isEnabled());
        QVERIFY(combo->isVisible());
        const auto panelPosition = panel.pos();
        QSignalSpy requested(&panel, &ResultPanel::taskRequested);
        QSignalSpy dismissed(&panel, &ResultPanel::dismissRequested);
        QSignalSpy activated(combo, &QComboBox::activated);
        const auto nativePosition = [](QWidget *widget, const QPoint &point) {
            const auto origin = widget->screen()->geometry().topLeft();
            return origin + (widget->mapToGlobal(point) - origin) * widget->devicePixelRatioF();
        };
        const auto position = nativePosition(combo, QPoint(arrow ? combo->width() - 12 : 14, combo->height() / 2));
        QProcess click;
        click.start("xdotool", {"mousemove", "--sync", QString::number(position.x()), QString::number(position.y()), "click", "1"});
        QVERIFY(click.waitForStarted());
        QTRY_VERIFY_WITH_TIMEOUT(click.state() == QProcess::NotRunning, 3000);
        QCOMPARE(click.exitCode(), 0);
        QTRY_VERIFY_WITH_TIMEOUT(combo->view()->isVisible(), 3000);
        QCOMPARE(requested.size(), 0);
        QCOMPARE(panel.pos(), panelPosition);
        const auto screenshots = qEnvironmentVariable("AI_SELECTION_DROPDOWN_SCREENSHOTS");
        if (!screenshots.isEmpty()) {
            QVERIFY(panel.grab().save(screenshots + "/" + QTest::currentDataTag() + "-panel.png"));
            QVERIFY(combo->view()->window()->grab().save(screenshots + "/" + QTest::currentDataTag() + ".png"));
        }
        const auto index = combo->model()->index(combo->findData(choice), combo->modelColumn(), combo->rootModelIndex());
        QVERIFY(index.isValid());
        const auto optionRect = combo->view()->visualRect(index);
        QVERIFY(combo->view()->viewport()->rect().contains(optionRect.center()));
        const auto optionPosition = nativePosition(combo->view()->viewport(), optionRect.center());
        click.start("xdotool", {"mousemove", "--sync", QString::number(optionPosition.x()), QString::number(optionPosition.y()), "click", "1"});
        QVERIFY(click.waitForStarted());
        QTRY_VERIFY_WITH_TIMEOUT(click.state() == QProcess::NotRunning, 3000);
        QCOMPARE(click.exitCode(), 0);
        QTRY_VERIFY_WITH_TIMEOUT(!combo->view()->isVisible(), 3000);
        QCOMPARE(combo->currentData().toString(), choice);
        QCOMPARE(activated.size(), 1);
        QCOMPARE(activated.first().first().toInt(), combo->findData(choice));
        const bool sourceOnly = control == "resultSourceLanguage";
        QCOMPARE(requested.size(), sourceOnly ? 0 : 1);
        if (!sourceOnly) {
            QCOMPARE(requested.first().first().toString(), control == "resultSkill" ? choice : initialSkill);
            QVERIFY(panel.findChild<QPlainTextEdit *>("modelOutput")->toPlainText().isEmpty());
            QVERIFY(!panel.findChild<QPushButton *>("copyResult")->isEnabled());
        } else {
            QCOMPARE(panel.findChild<QPlainTextEdit *>("modelOutput")->toPlainText(),
                QString("Synthetic UI fixture, not a model response"));
        }
        QCOMPARE(dismissed.size(), 0);
        QVERIFY(panel.isVisible());
        const auto cancelPosition = nativePosition(combo, combo->rect().center());
        click.start("xdotool", {"mousemove", "--sync", QString::number(cancelPosition.x()), QString::number(cancelPosition.y()), "click", "1"});
        QVERIFY(click.waitForStarted());
        QTRY_VERIFY_WITH_TIMEOUT(click.state() == QProcess::NotRunning, 3000);
        QCOMPARE(click.exitCode(), 0);
        QTRY_VERIFY_WITH_TIMEOUT(combo->view()->isVisible(), 3000);
        click.start("xdotool", {"key", "Escape"});
        QVERIFY(click.waitForStarted());
        QTRY_VERIFY_WITH_TIMEOUT(click.state() == QProcess::NotRunning, 3000);
        QCOMPARE(click.exitCode(), 0);
        QTRY_VERIFY_WITH_TIMEOUT(!combo->view()->isVisible(), 3000);
        QCOMPARE(dismissed.size(), 0);
        QCOMPARE(requested.size(), sourceOnly ? 0 : 1);
        QCOMPARE(activated.size(), 1);
        QTest::keyClick(&panel, Qt::Key_Escape);
        QCOMPARE(dismissed.size(), 1);
    }
    void translationDropdownsRespectTaskAndWritebackGuards()
    {
        ResultPanel panel(QStringLiteral("翻译"), "Synthetic guard source");
        QSignalSpy requested(&panel, &ResultPanel::taskRequested);
        const auto controls = QList<QComboBox *>{panel.findChild<QComboBox *>("resultSkill"),
            panel.findChild<QComboBox *>("resultSourceLanguage"), panel.findChild<QComboBox *>("resultTranslationTarget")};
        for (auto *control : controls) {
            QVERIFY(control);
            QVERIFY(control->isEnabled());
        }
        panel.begin({}, "Synthetic task in progress");
        for (auto *control : controls) QVERIFY(!control->isEnabled());
        panel.fail("Synthetic task stopped", true);
        for (auto *control : controls) QVERIFY(control->isEnabled());
        panel.begin({}, "Synthetic second task in progress");
        panel.finish("Synthetic UI fixture, not a model response", "UI fixture ready");
        for (auto *control : controls) QVERIFY(control->isEnabled());
        panel.setWritebackAvailable(true);
        panel.setWritebackPending(true);
        for (auto *control : controls) QVERIFY(!control->isEnabled());
        panel.setWritebackPending(false);
        for (auto *control : controls) QVERIFY(control->isEnabled());
        QCOMPARE(requested.size(), 0);
    }
    void modelSettingsFocusDoesNotDrawNativeTextOutline_data()
    {
        modelSettingsHasIndependentStyleAndTextPadding_data();
    }
    void modelSettingsFocusDoesNotDrawNativeTextOutline()
    {
        QFETCH(bool, english);
        QFETCH(bool, dark);
        QFETCH(int, fontPixels);
        if (qEnvironmentVariable("AI_SELECTION_SYNTHETIC_SESSION") == "1")
            QVERIFY2(qApp->style()->objectName().contains("chameleon", Qt::CaseInsensitive),
                "Run the isolated focus regression with -style chameleon");
        QVERIFY(loadInterfaceTranslations(*qApp, "zh_CN"));
        QTranslator translation;
        QVERIFY(translation.load(":/i18n/ai-selection_en_US.qm"));
        if (english) qApp->installTranslator(&translation);
        ResultPanel panel(QStringLiteral("翻译"), "Synthetic focus regression");
        auto palette = panel.palette();
        palette.setColor(QPalette::Base, QColor(dark ? "#20232b" : "#ffffff"));
        palette.setColor(QPalette::Text, QColor(dark ? "#f2f4ff" : "#202534"));
        panel.setPalette(palette);
        panel.finish("Synthetic answer", "Complete");
        panel.show();
        auto *skill = panel.findChild<QComboBox *>("resultSkill");
        auto *settings = panel.findChild<QPushButton *>("resultSettings");
        QVERIFY(skill && settings);
        skill->setFocus(Qt::TabFocusReason);
        skill->setCurrentIndex(skill->findData(QStringLiteral("扩写")));
        panel.finish("Synthetic expanded answer", "Complete");
        settings->setStyleSheet(settings->styleSheet()
            + QString("QPushButton#resultSettings { font-size: %1px; }").arg(fontPixels));
        panel.activateWindow();
        settings->setFocus(Qt::TabFocusReason);
        QTRY_VERIFY(settings->hasFocus());
        QStyleOptionFocusRect focus;
        focus.initFrom(settings);
        focus.state |= QStyle::State_HasFocus | QStyle::State_KeyboardFocusChange;
        focus.rect = settings->rect();
        QImage outline(settings->size(), QImage::Format_ARGB32_Premultiplied);
        outline.fill(Qt::transparent);
        {
            QPainter painter(&outline);
            settings->style()->drawPrimitive(QStyle::PE_FrameFocusRect, &focus, &painter, settings);
        }
        QImage empty(outline.size(), outline.format());
        empty.fill(Qt::transparent);
        QVERIFY2(outline == empty, "Focused model settings must suppress the native outline, not only the button border");
        QStyleOptionButton option;
        option.initFrom(settings);
        const auto textRect = settings->style()->subElementRect(QStyle::SE_PushButtonContents, &option, settings);
        QVERIFY(textRect.width() >= settings->fontMetrics().horizontalAdvance(settings->text()));
        QVERIFY(textRect.height() >= settings->fontMetrics().height());
        QVERIFY(settings->width() - textRect.width() >= 16);
        QVERIFY(settings->height() - textRect.height() >= 8);
        const auto screenshots = qEnvironmentVariable("AI_SELECTION_FOCUS_SCREENSHOTS");
        if (!screenshots.isEmpty())
            QVERIFY(panel.grab().save(screenshots + QString("/focus-%1-%2-%3.png")
                .arg(english ? "en" : "zh").arg(dark ? "dark" : "light").arg(fontPixels)));
        QSignalSpy requested(&panel, &ResultPanel::settingsRequested);
        QTest::keyClick(settings, Qt::Key_Space);
        QCOMPARE(requested.size(), 1);
        QVERIFY(settings->hasFocus());
    }
    void onlySettingsIsANormalTaskbarWindowOnX11()
    {
        if (!qApp->platformName().contains("xcb") || qEnvironmentVariable("AI_SELECTION_SYNTHETIC_SESSION") != "1")
            QSKIP("Requires an explicitly isolated synthetic X11 session with a window manager");
        Dtk::Widget::DMainWindow settings;
        settings.setWindowIcon(applicationIcon());
        SelectionAnchor anchor(&settings);
        SelectionMenu menu(&settings);
        settings.show();
        anchor.show();
        menu.show();
        menu.findChild<QPushButton *>("moreButton")->click();
        auto *more = menu.findChild<QWidget *>("selectionMoreMenu");
        QVERIFY(more && more->isVisible());
        for (auto *widget : QList<QWidget *>{&settings, &anchor, &menu, more}) {
            QVERIFY(QTest::qWaitForWindowExposed(widget));
            QProcess property;
            property.start("xprop", {"-id", QString::number(widget->winId()), "_NET_WM_WINDOW_TYPE", "_NET_WM_STATE", "_NET_WM_ICON"});
            QVERIFY(property.waitForFinished());
            const auto output = property.readAllStandardOutput();
            if (widget == &settings) {
                QVERIFY(output.contains("_NET_WM_WINDOW_TYPE_NORMAL"));
                QVERIFY(!output.contains("_NET_WM_STATE_SKIP_TASKBAR"));
                QVERIFY(output.contains("_NET_WM_ICON(CARDINAL)"));
            } else {
                QVERIFY(output.contains("_NET_WM_WINDOW_TYPE_UTILITY"));
            }
        }
    }
    void resultSkipsTaskbarAndPagerOnX11()
    {
        if (!qApp->platformName().contains("xcb") || qEnvironmentVariable("AI_SELECTION_SYNTHETIC_SESSION") != "1")
            QSKIP("Requires an explicitly isolated synthetic X11 session with a window manager");
        ResultPanel panel(QStringLiteral("翻译"), "Synthetic selection");
        panel.show();
        QVERIFY(QTest::qWaitForWindowExposed(&panel));
        auto *platformHandle = panel.findChild<Dtk::Widget::DPlatformWindowHandle *>();
        const auto realId = platformHandle ? platformHandle->realWindowId() : 0;
        const auto managedId = realId ? realId : panel.winId();
        auto managed = [managedId] {
            QProcess clients;
            clients.start("xprop", {"-root", "_NET_CLIENT_LIST"});
            if (!clients.waitForFinished()) return false;
            return clients.readAllStandardOutput().contains(QByteArray("0x") + QByteArray::number(managedId, 16));
        };
        QTRY_VERIFY(managed());
        auto state = [&panel] {
            auto *handle = panel.findChild<Dtk::Widget::DPlatformWindowHandle *>();
            const auto realId = handle ? handle->realWindowId() : 0;
            const auto id = realId ? realId : panel.winId();
            QProcess property;
            property.start("xprop", {"-id", QString::number(id), "_NET_WM_STATE"});
            if (!property.waitForFinished()) return QByteArray();
            return property.readAllStandardOutput();
        };
        QTRY_VERIFY(state().contains("_NET_WM_STATE_SKIP_TASKBAR"));
        QTRY_VERIFY(state().contains("_NET_WM_STATE_SKIP_PAGER"));
        QCOMPARE(panel.windowType(), Qt::Window);
        QVERIFY(!panel.parentWidget());
        QVERIFY(Dtk::Gui::DWindowManagerHelper::getMotifFunctions(panel.windowHandle())
            .testFlag(Dtk::Gui::DWindowManagerHelper::FUNC_MOVE));
        panel.raise();
        panel.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&panel));
        const auto originalPosition = panel.pos();
        const auto dragStart = qApp->platformName() == "xcb"
            ? panel.frameGeometry().topLeft() + QPoint(panel.width() - 155, 10)
            : panel.titlebar()->mapToGlobal(QPoint(panel.width() - 155, 24));
        QProcess drag;
        drag.start("xdotool", {"mousemove", "--sync", QString::number(dragStart.x()), QString::number(dragStart.y()),
            "mousedown", "1", "sleep", "0.1", "mousemove", "--sync", QString::number(dragStart.x() + 15),
            QString::number(dragStart.y() + 10), "sleep", "0.2", "mousemove", "--sync", QString::number(dragStart.x() + 70),
            QString::number(dragStart.y() + 55), "sleep", "0.2", "mouseup", "1"});
        QVERIFY(drag.waitForStarted());
        QTRY_VERIFY(drag.state() == QProcess::NotRunning);
        QCOMPARE(drag.exitCode(), 0);
        QTRY_VERIFY((panel.pos() - originalPosition).manhattanLength() > 20);
        QVERIFY(panel.isVisible());
        QTRY_VERIFY(state().contains("_NET_WM_STATE_SKIP_TASKBAR"));
        panel.hide();
        panel.show();
        QVERIFY(QTest::qWaitForWindowExposed(&panel));
        QTRY_VERIFY(state().contains("_NET_WM_STATE_SKIP_TASKBAR"));
        QTRY_VERIFY(state().contains("_NET_WM_STATE_SKIP_PAGER"));
        panel.showMinimized();
        panel.showNormal();
        QVERIFY(QTest::qWaitForWindowExposed(&panel));
        QTRY_VERIFY(state().contains("_NET_WM_STATE_SKIP_TASKBAR"));
        QTRY_VERIFY(state().contains("_NET_WM_STATE_SKIP_PAGER"));
    }
    void modelSettingsHasIndependentStyleAndTextPadding_data()
    {
        QTest::addColumn<bool>("english");
        QTest::addColumn<bool>("dark");
        QTest::addColumn<int>("fontPixels");
        for (const bool english : {false, true})
            for (const bool dark : {false, true})
                for (const int fontPixels : {12, 18, 24})
                    QTest::newRow(qPrintable(QString("%1-%2-%3").arg(english ? "en" : "zh")
                        .arg(dark ? "dark" : "light").arg(fontPixels))) << english << dark << fontPixels;
    }
    void modelSettingsHasIndependentStyleAndTextPadding()
    {
        QFETCH(bool, english);
        QFETCH(bool, dark);
        QFETCH(int, fontPixels);
        QVERIFY(loadInterfaceTranslations(*qApp, "zh_CN"));
        QTranslator translation;
        QVERIFY(translation.load(":/i18n/ai-selection_en_US.qm"));
        if (english) qApp->installTranslator(&translation);
        ResultPanel panel(QStringLiteral("翻译"), "Synthetic selection");
        auto palette = panel.palette();
        palette.setColor(QPalette::Base, QColor(dark ? "#20232b" : "#ffffff"));
        palette.setColor(QPalette::Text, QColor(dark ? "#f2f4ff" : "#202534"));
        panel.setPalette(palette);
        panel.finish("Synthetic answer", "Complete");
        panel.show();
        auto *skill = panel.findChild<QComboBox *>("resultSkill");
        auto *settings = panel.findChild<QPushButton *>("resultSettings");
        QVERIFY(skill && settings);
        skill->setCurrentIndex(skill->findData(QStringLiteral("扩写")));
        QVERIFY2(!settings->styleSheet().isEmpty(), "Model settings must not inherit the result action button border");
        QVERIFY(settings->styleSheet().contains(":hover"));
        QVERIFY(settings->styleSheet().contains(":pressed"));
        settings->setStyleSheet(settings->styleSheet()
            + QString("QPushButton#resultSettings { font-size: %1px; }").arg(fontPixels));
        QTest::qWait(20);
        QCOMPARE(settings->font().pixelSize(), fontPixels);
        QTRY_VERIFY(panel.rect().contains(settings->mapTo(&panel, settings->rect().bottomRight())));
        QSignalSpy requested(&panel, &ResultPanel::settingsRequested);
        for (const auto state : QList<QStyle::State>{QStyle::State_None, QStyle::State_MouseOver,
            QStyle::State_MouseOver | QStyle::State_Sunken}) {
            settings->setDown(state.testFlag(QStyle::State_Sunken));
            QStyleOptionButton option;
            option.initFrom(settings);
            option.text = settings->text();
            option.state |= state;
            const auto textRect = settings->style()->subElementRect(QStyle::SE_PushButtonContents, &option, settings);
            QVERIFY2(textRect.width() >= settings->fontMetrics().horizontalAdvance(settings->text()),
                qPrintable(QString("Model settings width=%1 content=%2 text=%3").arg(settings->width())
                    .arg(textRect.width()).arg(settings->fontMetrics().horizontalAdvance(settings->text()))));
            QVERIFY2(textRect.height() >= settings->fontMetrics().height(),
                "Model settings text needs vertical breathing room");
            QVERIFY(settings->width() - textRect.width() >= 16);
            QVERIFY(settings->height() - textRect.height() >= 8);
            QVERIFY(panel.rect().contains(settings->mapTo(&panel, settings->rect().bottomRight())));
        }
        settings->setDown(false);
        QTest::mouseClick(settings, Qt::LeftButton);
        QCOMPARE(requested.size(), 1);
    }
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
        auto *source = card->findChild<QComboBox *>("resultSourceLanguage");
        auto *target = panel.findChild<QComboBox *>("resultTranslationTarget");
        QVERIFY(source && target);
        QCOMPARE(source->currentText(), QStringLiteral("自动检测"));
        QCOMPARE(source->count(), 1);
        QCOMPARE(source->currentData().toString(), QStringLiteral("auto"));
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
