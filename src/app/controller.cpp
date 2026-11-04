#include "controller.h"
#include "domain/contracts.h"
#include "startup.h"
#include "appidentity.h"
#include "modeldefaults.h"
#include "clouddefaults.h"
#include "ui/applicationinit.h"
#include "ui/featuresettings.h"
#include "ui/selectionanchor.h"
#include <DTitlebar>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QClipboard>
#include <QCloseEvent>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QFileInfo>
#include <QElapsedTimer>
#include <QFormLayout>
#include <QGuiApplication>
#include <QtGui/qguiapplication_platform.h>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScreen>
#include <QToolTip>
#include <QWindow>
#include <QScopedPointer>
#include <QScopeGuard>
#include <QScrollArea>
#include <QStackedWidget>
#include <QSignalBlocker>
#include <QSystemTrayIcon>
#include <QMenu>
#include <QFrame>
#include <QUuid>
#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>
#include <xcb/xcb.h>

namespace Selection {
static QString newId() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }
static bool applicationOwnsActiveWindow(WId restoringHost = 0, WId confirmingWindow = 0)
{
    if (QGuiApplication::platformName() != "xcb") return false;
    auto *native = qGuiApp->nativeInterface<QNativeInterface::QX11Application>();
    if (!native) { Log::write(Log::Level::Debug, "writeback.focus.guard", {{"code", "NO_NATIVE"}}); return false; }
    auto *connection = native->connection();
    if (!connection || xcb_connection_has_error(connection)) return false;
    const auto root = xcb_setup_roots_iterator(xcb_get_setup(connection)).data->root;
    auto *atom = xcb_intern_atom_reply(connection, xcb_intern_atom(connection, true, 18, "_NET_ACTIVE_WINDOW"), nullptr);
    if (!atom) return false;
    const auto atomId = atom->atom;
    free(atom);
    auto *reply = xcb_get_property_reply(connection,
        xcb_get_property(connection, false, root, atomId, XCB_ATOM_WINDOW, 0, 1), nullptr);
    if (!reply) return false;
    if (reply->type != XCB_ATOM_WINDOW || reply->format != 32 || xcb_get_property_value_length(reply) != 4) {
        free(reply);
        return false;
    }
    const auto active = *static_cast<xcb_window_t *>(xcb_get_property_value(reply));
    free(reply);
    if (!active) { Log::write(Log::Level::Debug, "writeback.focus.guard", {{"code", "FOCUS_GAP"}}); return restoringHost != 0; }
    if (active == restoringHost || (confirmingWindow && active == confirmingWindow)) return true;
    for (auto *widget : QApplication::topLevelWidgets())
        if (widget->testAttribute(Qt::WA_WState_Created) && widget->winId() == active) {
            Log::write(Log::Level::Debug, "writeback.focus.guard", {{"code", "OWN_APPLICATION"}});
            return true;
        }
    Log::write(Log::Level::Debug, "writeback.focus.guard", {{"code", "THIRD_APPLICATION"}});
    return false;
}
static bool requestHostActivation(WId host)
{
    if (QGuiApplication::platformName() != "xcb") return false;
    auto *native = qGuiApp->nativeInterface<QNativeInterface::QX11Application>();
    if (!native || !host) return false;
    auto *connection = native->connection();
    if (!connection || xcb_connection_has_error(connection)) return false;
    auto *atom = xcb_intern_atom_reply(connection, xcb_intern_atom(connection, true, 18, "_NET_ACTIVE_WINDOW"), nullptr);
    if (!atom) return false;
    const auto atomId = atom->atom;
    free(atom);
    if (!atomId) return false;
    xcb_client_message_event_t event{};
    event.response_type = XCB_CLIENT_MESSAGE;
    event.format = 32;
    event.window = xcb_window_t(host);
    event.type = atomId;
    event.data.data32[0] = 1;
    event.data.data32[1] = XCB_CURRENT_TIME;
    xcb_send_event(connection, false, xcb_setup_roots_iterator(xcb_get_setup(connection)).data->root,
        XCB_EVENT_MASK_SUBSTRUCTURE_REDIRECT | XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY,
        reinterpret_cast<const char *>(&event));
    xcb_flush(connection);
    return true;
}
static void place(QWidget *widget, const QPoint &point)
{
    auto *screen = QGuiApplication::screenAt(point);
    if (!screen) screen = QGuiApplication::primaryScreen();
    if (!screen) return;
    const auto bounds = screen->availableGeometry();
    if (!qobject_cast<ResultPanel *>(widget)) widget->adjustSize();
    widget->move(qBound(bounds.left(), point.x(), qMax(bounds.left(), bounds.right() - widget->width() + 1)),
        qBound(bounds.top(), point.y(), qMax(bounds.top(), bounds.bottom() - widget->height() + 1)));
}
static void wrapSettingsToggles(QWidget *root)
{
    for (auto *control : root->findChildren<QCheckBox *>()) {
        auto *parentLayout = control->parentWidget()->layout();
        if (!parentLayout || control->text().isEmpty()) continue;
        auto *row = new QWidget(control->parentWidget());
        auto *item = parentLayout->replaceWidget(control, row, Qt::FindDirectChildrenOnly);
        if (!item) { delete row; continue; }
        delete item;
        auto *rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(0, 0, 0, 0);
        auto *label = new QLabel(control->text(), row);
        label->setWordWrap(true);
        label->setBuddy(control);
        label->setProperty("settingsToggleLabel", true);
        control->setAccessibleName(control->text());
        control->setText({});
        rowLayout->addWidget(control, 0, Qt::AlignTop);
        rowLayout->addWidget(label, 1);
    }
}
Controller::Controller(bool diagnosticOnly, QObject *parent, const QString &selectionBackend, bool uosCompatibilityExperiment)
    : QObject(parent), settings_("internal.ai-selection", "ai-selection-dev"), diagnosticOnly_(diagnosticOnly), uosCompatibilityExperiment_(uosCompatibilityExperiment), selectionBackend_(selectionBackend)
{
    preferences_ = FeaturePreferences::load(settings_);
    credentialsPending_ = !diagnosticOnly_ && !uosCompatibilityExperiment_;
    window_.setWindowTitle(tr("AI 划词 · 设置"));
    window_.setWindowIcon(applicationIcon());
    window_.resize(880, 640);
    window_.setMinimumSize(700, 500);
    auto *central = new QWidget(&window_);
    central->setObjectName("settingsRoot");
    central->setStyleSheet("QWidget#settingsRoot { background: palette(window); } QFrame#settingsCard { background: palette(base); border: 1px solid palette(midlight); border-radius: 14px; } QGroupBox { background: palette(base); border: 1px solid palette(midlight); border-radius: 14px; margin-top: 12px; padding: 16px 12px 12px; } QGroupBox::title { subcontrol-origin: margin; left: 14px; padding: 0 5px; } QPushButton { background: palette(button); color: palette(button-text); border: 1px solid palette(midlight); border-radius: 9px; padding: 7px 12px; } QPushButton:hover:enabled { background: palette(light); border-color: palette(highlight); } QPushButton:pressed:enabled { background: palette(highlight); color: palette(highlighted-text); border-color: palette(highlight); } QPushButton:disabled { color: palette(mid); } QFrame#settingsFooter { border-top: 1px solid palette(midlight); }");
    auto *outer = new QVBoxLayout(central);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    auto *header = new QWidget(central);
    auto *headerLayout = new QVBoxLayout(header);
    headerLayout->setContentsMargins(22, 8, 0, 8);
    headerLayout->setSpacing(3);
    auto *title = new QLabel(tr("AI 划词"), header);
    title->setObjectName("settingsTitle");
    title->setStyleSheet("font-size: 20px; font-weight: 700;");
    headerLayout->addWidget(title);
    auto *subtitle = new QLabel(tr("管理划词开关、技能、模型和隐私设置"), header);
    subtitle->setObjectName("settingsSubtitle");
    subtitle->setWordWrap(true);
    headerLayout->addWidget(subtitle);
    window_.titlebar()->setTitle(QString());
    window_.titlebar()->setMenuVisible(false);
    window_.titlebar()->setFixedHeight(72);
    window_.titlebar()->setCustomWidget(header, false);
    auto *bodyLayout = new QHBoxLayout;
    bodyLayout->setContentsMargins(0, 0, 0, 0);
    bodyLayout->setSpacing(0);
    auto *navigation = new QListWidget(central);
    settingsNavigation_ = navigation;
    navigation->setObjectName("settingsNavigation");
    navigation->setFixedWidth(190);
    navigation->setWordWrap(true);
    navigation->setTextElideMode(Qt::ElideNone);
    navigation->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    navigation->setFrameShape(QFrame::NoFrame);
    navigation->setStyleSheet("QListWidget { padding: 14px 10px; background: palette(alternate-base); } QListWidget::item { color: transparent; border-radius: 10px; margin: 2px 0; } QListWidget::item:selected { background: rgba(101,84,255,32); color: transparent; border-left: 3px solid #6554ff; }");
    for (const auto &label : {tr("AI 划词"), tr("唤醒与兼容"), tr("技能管理"), tr("模型配置"), tr("隐私与数据")})
        navigation->addItem(label);
    for (int row = 0; row < navigation->count(); ++row) {
        auto *item = navigation->item(row);
        item->setSizeHint(QSize(150, 52));
        auto *label = new QLabel(item->text(), navigation);
        label->setWordWrap(true);
        label->setContentsMargins(12, 4, 8, 4);
        label->setStyleSheet("color: palette(text); background: transparent;");
        label->setAttribute(Qt::WA_TransparentForMouseEvents);
        navigation->setItemWidget(item, label);
    }
    bodyLayout->addWidget(navigation);
    auto *stack = new QStackedWidget(central);
    stack->setObjectName("settingsStack");
    auto makePage = [stack](const QString &heading, bool grouped = true) {
        auto *scroll = new QScrollArea(stack);
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        auto *page = new QWidget(scroll);
        auto *pageLayout = new QVBoxLayout(page);
        pageLayout->setContentsMargins(22, 20, 22, 20);
        pageLayout->setSpacing(14);
        auto *label = new QLabel(heading, page);
        label->setStyleSheet("font-size: 17px; font-weight: 600;");
        pageLayout->addWidget(label);
        scroll->setWidget(page);
        stack->addWidget(scroll);
        if (!grouped) return pageLayout;
        auto *card = new QFrame(page);
        card->setObjectName("settingsCard");
        auto *cardLayout = new QVBoxLayout(card);
        cardLayout->setContentsMargins(16, 16, 16, 16);
        cardLayout->setSpacing(14);
        pageLayout->addWidget(card);
        pageLayout->addStretch();
        return cardLayout;
    };
    auto *layout = makePage(tr("AI 划词"));
    auto *wakeLayout = makePage(tr("唤醒与兼容"));
    auto *skillsLayout = makePage(tr("技能管理"), false);
    auto *modelLayout = makePage(tr("模型配置"));
    auto *privacyLayout = makePage(tr("隐私与数据"));
    skillsLayout_ = skillsLayout;
    privacyLayout_ = privacyLayout;
    skillsPlaceholder_ = new QLabel(tr("正在加载技能设置…"), skillsLayout->parentWidget());
    skillsPlaceholder_->setObjectName("skillsPlaceholder");
    skillsLayout->addWidget(skillsPlaceholder_);
    bodyLayout->addWidget(stack, 1);
    outer->addLayout(bodyLayout, 1);
    skillsPrewarm_.setSingleShot(true);
    connect(&skillsPrewarm_, &QTimer::timeout, this, [this] {
        if (window_.isVisible()) ensureFeatureSettings();
    });
    connect(navigation, &QListWidget::currentRowChanged, stack, &QStackedWidget::setCurrentIndex);
    connect(navigation, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row == int(SettingsPage::Skills)) {
            startSkillsPageTiming();
        } else {
            ++skillsPageRevision_;
            skillsPageSelected_ = false;
        }
        if (row == int(SettingsPage::Skills) || row == int(SettingsPage::Privacy))
            skillsPrewarm_.start(0);
    });
    navigation->setCurrentRow(0);
    auto *notice = new QLabel(tr("登录桌面后后台运行，默认云端 GPT；也可切换本地 Ollama。\n只有点击技能/发送问题时才发送选区和问题；追问会携带本次会话已完成的问答。云端请求可能产生 API 费用。\n当前仅面向已适配的 X11 桌面会话，不保存历史。Fcitx兼容写回需桥接插件，不保证原子替换；独立插入尚未实现。"));
    notice->setWordWrap(true);
    layout->addWidget(notice);
    auto *autostart = new QCheckBox(tr("登录桌面时自动启动，常驻后台"));
    autostart_ = autostart;
    autostart_->setObjectName("autostartEnabled");
    autostart->setChecked(autostartEnabled());
    autostart->setEnabled(!diagnosticOnly_);
    layout->addWidget(autostart);
    enabled_ = new QCheckBox(tr("启用鼠标划词（锁屏时暂停，解锁后恢复）"));
    enabled_->setChecked(!diagnosticOnly_ && settings_.value("capture/enabled", true).toBool());
    enabled_->setObjectName("captureEnabled");
    captureEnabled_ = enabled_->isChecked();
    enabled_->setEnabled(!diagnosticOnly_ && qEnvironmentVariable("XDG_SESSION_TYPE") == "x11");
    layout->addWidget(enabled_);
    fcitxWriteback_ = new QCheckBox(tr("启用Fcitx5兼容写回（需插件，点击写回直接提交）"));
    fcitxWriteback_->setObjectName("fcitxWritebackEnabled");
    fcitxWriteback_->setChecked(settings_.value("writeback/fcitxEnabled", true).toBool());
    writebackEnabled_ = fcitxWriteback_->isChecked();
    fcitxWriteback_->setEnabled(!diagnosticOnly_);
    wakeLayout->addWidget(fcitxWriteback_);
    auto *wakeNotice = new QLabel(tr("鼠标拖选或双击选中文字后自动显示入口；当前不提供快捷键唤醒。"));
    wakeNotice->setWordWrap(true);
    wakeLayout->insertWidget(1, wakeNotice);
    writeTimeout_.setSingleShot(true);
    connect(&writeTimeout_, &QTimer::timeout, this, [this] {
        if (!writeTransaction_.isEmpty())
            finishWriteback(tr("写回结果无法确认，请检查原应用；不会自动重试。"));
    });
    writeDispatch_.setSingleShot(true);
    connect(&writeDispatch_, &QTimer::timeout, this, [this] {
        if (writeTransaction_.isEmpty()) return;
        const auto transaction = writeTransaction_;
        const auto text = pendingWriteText_;
        const auto selection = pendingWriteSelection_;
        const auto session = pendingWriteSession_;
        pendingWriteText_.clear();
        pendingWriteSelection_.clear();
        pendingWriteSession_.clear();
        const bool valid = result_ && channel_ && channel_->isOpen() && !generation_.isEmpty() && fcitxAvailable_
            && session == session_ && selection == snapshot_.value("selection_id")
            && effectiveSelection_ == snapshot_.value("text").toString()
            && !text.isEmpty() && text.toUtf8().size() <= MaximumOutputBytes;
        if (!valid) {
            if (channel_ && !generation_.isEmpty()) channel_->send(envelope("CancelFcitx", generation_,
                {{"session_generation", session}, {"selection_id", selection}}));
            finishWriteback(tr("写回条件已失效或连接不可用，未提交；请重新划词或复制结果。"));
            return;
        }
        writeDispatched_ = true;
        if (!channel_->send(envelope("FcitxCommit", generation_, {{"transaction_id", transaction},
            {"session_generation", session}, {"selection_id", selection}, {"text", text}}))) {
            finishWriteback(tr("写回结果无法确认，请检查原应用；不会自动重试。"));
            return;
        }
        writeTimeout_.start(4000);
    });
    auto *form = new QFormLayout;
    auto *language = new QComboBox;
    language_ = language;
    language->setObjectName("interfaceLanguage");
    language->addItem(tr("跟随系统"), "system");
    language->addItem(QStringLiteral("简体中文"), "zh_CN");
    language->addItem(QStringLiteral("English"), "en_US");
    language->setCurrentIndex(qMax(0, language->findData(settings_.value("ui/language", "system"))));
    auto *languageForm = new QFormLayout;
    languageForm->setRowWrapPolicy(QFormLayout::WrapLongRows);
    languageForm->addRow(tr("界面语言（重启后生效）"), language);
    layout->addLayout(languageForm);
    form->setRowWrapPolicy(QFormLayout::WrapLongRows);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    mode_ = new QComboBox;
    mode_->setObjectName("modelMode");
    mode_->addItem(tr("云端 GPT（默认）"), "cloud");
    mode_->addItem(tr("本地 Ollama（不外发）"), "local");
    mode_->setCurrentIndex(settings_.value("ai/mode", DefaultModelMode).toString() == "local" ? 1 : 0);
    form->addRow(tr("模型模式"), mode_);
    cloudEndpoint_ = new QLineEdit(settings_.value("cloud/endpoint", DefaultCloudEndpoint).toString());
    cloudEndpoint_->setObjectName("cloudEndpoint");
    cloudEndpoint_->setPlaceholderText(DefaultCloudEndpoint);
    cloudEndpoint_->setToolTip(tr("填写完整 Responses 接口地址，不是网站首页、API Key 或 /chat/completions 地址。"));
    cloudModel_ = new QLineEdit(settings_.value("cloud/model", DefaultCloudModel).toString());
    cloudModel_->setObjectName("cloudModel");
    cloudModel_->setPlaceholderText(DefaultCloudModel);
    keyInput_ = new QLineEdit;
    keyInput_->setObjectName("apiKeyInput");
    keyInput_->setEchoMode(QLineEdit::Password);
    keyInput_->setPlaceholderText(tr("填写你自己的 API Key；不会使用当前 AI 对话的内部凭据"));
    auto *keyRow = new QWidget;
    auto *keyLayout = new QHBoxLayout(keyRow);
    keyLayout->setContentsMargins(0, 0, 0, 0);
    keyVisibility_ = new QPushButton(tr("显示"));
    keyVisibility_->setObjectName("toggleApiKeyVisibility");
    keyVisibility_->setAccessibleName(tr("显示 API Key"));
    keyVisibility_->setEnabled(!diagnosticOnly_ && !uosCompatibilityExperiment_);
    keyLayout->addWidget(keyInput_, 1);
    keyLayout->addWidget(keyVisibility_);
    connect(keyInput_, &QLineEdit::textEdited, this, [this] { savedKeyPreview_ = false; });
    connect(keyVisibility_, &QPushButton::clicked, this, [this] {
        if (keyInput_->echoMode() == QLineEdit::Normal) {
            hideApiKey();
            return;
        }
        if (credentialsPending_ || diagnosticOnly_ || uosCompatibilityExperiment_) return;
        if (keyInput_->text().isEmpty() && !cloudKey_.isEmpty()) {
            keyInput_->setText(cloudKey_);
            savedKeyPreview_ = true;
        }
        keyInput_->setEchoMode(QLineEdit::Normal);
        keyVisibility_->setText(tr("隐藏"));
        keyVisibility_->setAccessibleName(tr("隐藏 API Key"));
    });
    connect(settingsNavigation_, &QListWidget::currentRowChanged, this, [this] { hideApiKey(); });
    form->addRow(tr("云端 Responses 地址"), cloudEndpoint_);
    form->addRow(tr("云端模型"), cloudModel_);
    form->addRow(QStringLiteral("API Key"), keyRow);
    endpoint_ = new QLineEdit(settings_.value("local/endpoint", "http://127.0.0.1:11434/api/chat").toString());
    model_ = new QLineEdit(settings_.value("local/model").toString());
    model_->setObjectName("localModel");
    endpoint_->setAccessibleName(tr("本地推理地址"));
    model_->setAccessibleName(tr("本地模型名称"));
    form->addRow(tr("本地 endpoint"), endpoint_);
    form->addRow(tr("已安装的模型"), model_);
    auto updateMode = [this, form, keyRow] {
        const bool local = mode_->currentData().toString() == "local";
        if (local) hideApiKey();
        form->setRowVisible(endpoint_, local);
        form->setRowVisible(model_, local);
        form->setRowVisible(cloudEndpoint_, !local);
        form->setRowVisible(cloudModel_, !local);
        form->setRowVisible(keyRow, !local);
    };
    connect(mode_, &QComboBox::currentIndexChanged, this, updateMode);
    updateMode();
    modelLayout->addLayout(form);
    auto *credentialNotice = new QLabel(tr("API Key 默认隐藏；点击“显示”可查看输入内容或已保存的 Key。留空可保持原 Key 不变。"));
    credentialNotice->setObjectName("credentialNotice");
    credentialNotice->setWordWrap(true);
    modelLayout->addWidget(credentialNotice);
    keyStatus_ = new QLabel(tr("正在读取 API Key 配置…"));
    keyStatus_->setObjectName("apiKeyStatus");
    keyStatus_->setWordWrap(true);
    modelLayout->addWidget(keyStatus_);
    modelStatus_ = new QLabel;
    modelStatus_->setObjectName("modelStatus");
    modelStatus_->setWordWrap(true);
    modelLayout->addWidget(modelStatus_);
    save_ = new QPushButton(tr("保存模型配置"));
    save_->setObjectName("saveModelConfig");
    save_->setToolTip(tr("立即保存模型配置；取消不会撤销。"));
    save_->setEnabled(!diagnosticOnly_);
    connect(save_, &QPushButton::clicked, this, [this] {
        applyingDraft_ = false;
        closeAfterSave_ = false;
        settingsFeedback_->clear();
        save();
        if (settingsFeedback_->text().isEmpty()) settingsFeedback_->setText(modelStatus_->text());
    });
    modelLayout->addWidget(save_);
    test_ = new QPushButton(tr("测试已保存的云端配置（发送固定测试文本，可能产生费用）"));
    test_->setObjectName("testSavedCloudConfig");
    auto *testNotice = new QLabel(test_->text());
    testNotice->setWordWrap(true);
    modelLayout->addWidget(testNotice);
    test_->setText(tr("测试已保存配置"));
    test_->setEnabled(!diagnosticOnly_);
    modelLayout->addWidget(test_);
    auto *clearKey = new QPushButton(tr("删除已保存的 API Key"));
    clearKey->setObjectName("deleteSavedKey");
    clearKey->setToolTip(tr("立即删除已保存的凭据；取消不会恢复。"));
    clearKey->setEnabled(!diagnosticOnly_ && !uosCompatibilityExperiment_);
    modelLayout->addWidget(clearKey);
    connect(clearKey, &QPushButton::clicked, this, [this] {
        if (diagnosticOnly_ || uosCompatibilityExperiment_) return;
        hideApiKey();
        dismiss();
        connectionTest_.cancel();
        settings_.setValue("cloud/bundledDisabled", true);
        settings_.sync();
        cloudKey_.clear();
        clearingKey_ = true;
        pendingKey_.clear();
        modelStatus_->setText(tr("正在删除 API Key 配置…"));
        credentials_.save({}, {});
    });
    connect(&credentials_, &Credentials::loaded, this, [this](const QString &key, bool success) {
        credentialsPending_ = false;
        if (diagnosticOnly_ || uosCompatibilityExperiment_) return;
        cloudKey_ = resolveCloudKey(QUrl(settings_.value("cloud/endpoint", DefaultCloudEndpoint).toString()),
            key, diagnosticOnly_ || uosCompatibilityExperiment_ ? QString() : bundledCloudKey(),
            settings_.value("cloud/bundledDisabled", false).toBool());
        keyStatus_->setText(!success ? tr("API Key 配置读取失败；请重新填写并保存。")
            : !cloudKey_.isEmpty() ? tr("已读取 API Key 配置；输入框留空保持原 Key 不变。")
            : tr("尚未配置 API Key；请填写后保存。"));
    });
    connect(&credentials_, &Credentials::saved, this, [this](bool success) {
        credentialsPending_ = false;
        if (diagnosticOnly_ || uosCompatibilityExperiment_) return;
        hideApiKey();
        save_->setEnabled(!diagnosticOnly_);
        if (!success) {
            pendingKey_.clear();
            clearingKey_ = false;
            keyStatus_->setText(tr("API Key 保存或删除失败；输入框已保留，请重试。"));
            modelStatus_->setText(tr("保存失败，未启用新模型配置。"));
            if (applyingDraft_) settingsFeedback_->setText(modelStatus_->text());
            applyingDraft_ = false;
            closeAfterSave_ = false;
            return;
        }
        cloudKey_ = pendingKey_;
        credentialsPending_ = false;
        pendingKey_.clear();
        keyInput_->clear();
        keyStatus_->setText(cloudKey_.isEmpty() ? tr("API Key 已删除。") : tr("API Key 已保存。"));
        if (!clearingKey_) applySettings();
        else modelStatus_->setText(tr("已删除 API Key；云端暂不可用。"));
        clearingKey_ = false;
    });
    connect(test_, &QPushButton::clicked, this, [this] {
        hideApiKey();
        Log::write(Log::Level::Info, "settings.test.start");
        cloudTestPhase_ = "preflight";
        cloudTestHttpStatus_ = 0;
        cloudTestNetworkError_ = 0;
        cloudTestElapsedMs_ = 0;
        Log::write(Log::Level::Info, "settings.test.phase", {{"phase", cloudTestPhase_}});
        if (diagnosticOnly_ || uosCompatibilityExperiment_) {
            Log::write(Log::Level::Error, "settings.test.rejected", {{"code", "DIAGNOSTIC_MODE"}});
            modelStatus_->setText(tr("诊断模式禁止模型请求。"));
            return;
        }
        if (credentialsPending_) {
            modelStatus_->setText(tr("正在读取模型凭据，请稍后重试。"));
            return;
        }
        if (!keyInput_->text().trimmed().isEmpty()) {
            Log::write(Log::Level::Error, "settings.test.rejected", {{"code", "KEY_NOT_SAVED"}});
            modelStatus_->setText(tr("输入框中有未保存的 Key，请先点击“保存模型配置”，再测试。")); return;
        }
        if (cloudKey_.isEmpty()) {
            Log::write(Log::Level::Error, "settings.test.rejected", {{"code", "KEY_MISSING"}});
            modelStatus_->setText(tr("请先填写并保存 API Key。")); return;
        }
        connectionTest_.cancel();
        cloudTestPhase_ = "credentials_verified";
        Log::write(Log::Level::Info, "settings.test.phase", {{"phase", cloudTestPhase_}});
        modelStatus_->setText(tr("正在测试云端连接…"));
        connectionTest_.start(QUrl(settings_.value("cloud/endpoint", DefaultCloudEndpoint).toString()),
            settings_.value("cloud/model", DefaultCloudModel).toString(), cloudKey_,
            {QJsonObject{{"role", "user"}, {"content", "Reply with OK."}}});
    });
    connect(&connectionTest_, &OpenAIProvider::phaseChanged, this,
        [this](const QString &phase, int httpStatus, int networkError, qint64 elapsedMs) {
        cloudTestPhase_ = phase;
        cloudTestHttpStatus_ = httpStatus;
        cloudTestNetworkError_ = networkError;
        cloudTestElapsedMs_ = elapsedMs;
        Log::write(Log::Level::Info, "settings.test.phase", {{"phase", phase}, {"http_status", httpStatus},
            {"network_error", networkError}, {"elapsed_ms", elapsedMs}});
        modelStatus_->setText(tr("云端测试阶段：%1（%2） · HTTP %3 · 网络错误 %4 · %5 ms")
            .arg(cloudPhaseLabel(phase), phase).arg(httpStatus).arg(networkError).arg(elapsedMs));
    });
    connect(&connectionTest_, &OpenAIProvider::completed, this, [this] {
        hideApiKey();
        Log::write(Log::Level::Info, "settings.test.completed");
        modelStatus_->setText(tr("云端连接成功，可以开始划词。"));
    });
    connect(&connectionTest_, &OpenAIProvider::failed, this, [this](const QString &code) {
        hideApiKey();
        Log::write(Log::Level::Error, "settings.test.failed", {{"code", code}});
        modelStatus_->setText(tr("云端测试失败（%1）；阶段 %2（%3） · HTTP %4 · 网络错误 %5 · %6 ms。%7 不会显示服务原始正文。")
            .arg(code, cloudPhaseLabel(cloudTestPhase_), cloudTestPhase_).arg(cloudTestHttpStatus_)
            .arg(cloudTestNetworkError_).arg(cloudTestElapsedMs_).arg(cloudFailureHint(code)));
    });
    if (!diagnosticOnly_ && !uosCompatibilityExperiment_) QTimer::singleShot(0, this, [this] {
        credentials_.loadAsync(QUrl(settings_.value("cloud/endpoint", DefaultCloudEndpoint).toString()).toString());
    });
    privacyLayout->addWidget(new QLabel(tr("隐藏的来源应用（按可执行路径识别，可逐项恢复）")));
    hiddenList_ = new QListWidget;
    hidden_ = settings_.value("hidden/executables").toStringList();
    hiddenList_->setObjectName("hiddenApplications");
    for (const auto &executable : hidden_) addHiddenApplication(executable);
    privacyLayout->addWidget(hiddenList_);
    auto *restore = new QPushButton(tr("恢复所选应用"));
    restore->setObjectName("restoreHiddenApplication");
    connect(restore, &QPushButton::clicked, this, [this] {
        auto *item = hiddenList_->currentItem();
        if (!item) return;
        delete item;
    });
    privacyLayout->addWidget(restore);
    for (auto *pageLayout : {layout, wakeLayout, skillsLayout, modelLayout, privacyLayout}) pageLayout->addStretch();
    auto *logLevel = new QComboBox(central);
    logLevel->setToolTip(tr("立即调整本次运行的日志等级，不随取消恢复。"));
    logLevel->setObjectName("diagnosticLogLevel");
    for (const auto &level : {QStringLiteral("off"), QStringLiteral("error"), QStringLiteral("info"), QStringLiteral("debug")})
        logLevel->addItem(level, level);
    logLevel->setCurrentIndex(logLevel->findData(Log::levelName(Log::level())));
    wakeLayout->addWidget(new QLabel(tr("诊断日志等级（仅本次运行，不保存正文或凭据）"), central));
    wakeLayout->addWidget(logLevel);
    connect(logLevel, &QComboBox::currentIndexChanged, this, [this, logLevel] {
        Log::Level level;
        if (Log::parseLevel(logLevel->currentData().toString(), level)) setLogLevel(level);
    });
    status_ = new QLabel(tr("正在启动私有选区代理…"));
    status_->setWordWrap(true);
    wakeLayout->addWidget(status_);
    auto *recover = new QPushButton(tr("恢复当前结果"));
    recover->setObjectName("restoreResult");
    connect(recover, &QPushButton::clicked, this, &Controller::restoreResult);
    wakeLayout->addWidget(recover);
    auto *quit = new QPushButton(tr("退出应用"));
    connect(quit, &QPushButton::clicked, qApp, &QApplication::quit);
    wakeLayout->addWidget(quit);
    auto *footer = new QFrame(central);
    footer->setObjectName("settingsFooter");
    auto *footerLayout = new QHBoxLayout(footer);
    footerLayout->setContentsMargins(22, 10, 22, 10);
    settingsFeedback_ = new QLabel(footer);
    settingsFeedback_->setObjectName("settingsFeedback");
    settingsFeedback_->setWordWrap(true);
    footerLayout->addWidget(settingsFeedback_, 1);
    auto *cancelSettings = new QPushButton(tr("取消"), footer);
    cancelSettings->setObjectName("cancelSettings");
    auto *applySettings = new QPushButton(tr("应用"), footer);
    applySettings->setObjectName("applySettings");
    auto *saveSettings = new QPushButton(tr("保存"), footer);
    saveSettings->setObjectName("saveSettings");
    footerLayout->addWidget(cancelSettings);
    footerLayout->addWidget(applySettings);
    footerLayout->addWidget(saveSettings);
    saveSettings->setStyleSheet("QPushButton { background: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 #5b73ff, stop:1 #783dff); color: white; border-radius: 9px; padding: 8px 18px; } QPushButton:hover:enabled { background: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 #6c82ff, stop:1 #8d5fff); } QPushButton:pressed:enabled { background: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 #4a5fd6, stop:1 #642fc5); } QPushButton:disabled { background: palette(midlight); color: palette(mid); border-color: palette(midlight); }");
    outer->addWidget(footer);
    connect(cancelSettings, &QPushButton::clicked, this, [this] { resetSettingsDraft(); window_.hide(); });
    connect(applySettings, &QPushButton::clicked, this, [this] { saveSettingsDraft(false); });
    connect(saveSettings, &QPushButton::clicked, this, [this] { saveSettingsDraft(true); });
    window_.setCentralWidget(central);
    wrapSettingsToggles(central);
    qApp->installEventFilter(this);
    connect(&provider_, &OllamaProvider::textChanged, this, [this](const QString &text) {
        if (result_ && conversation_.active()) result_->updateText(text);
    });
    connect(&provider_, &OllamaProvider::completed, this, [this](const QString &text) {
        if (result_ && conversation_.complete(text)) result_->finish(text, tr("本地生成完成 · 纯文本"));
    });
    connect(&provider_, &OllamaProvider::failed, this, [this](const QString &code) {
        if (!conversation_.active()) return;
        conversation_.cancel();
        if (result_) result_->fail(tr("本地请求失败（%1）；检查本地服务或在设置切换云端。部分结果不可复制。").arg(code), true);
    });
    connect(&cloud_, &OpenAIProvider::textChanged, this, [this](const QString &text) {
        if (result_ && conversation_.active()) result_->updateText(text);
    });
    connect(&cloud_, &OpenAIProvider::completed, this, [this](const QString &text) {
        if (result_ && conversation_.complete(text)) result_->finish(text, tr("云端生成完成 · 纯文本"));
    });
    connect(&cloud_, &OpenAIProvider::failed, this, [this](const QString &code) {
        if (!conversation_.active()) return;
        conversation_.cancel();
        if (result_) result_->fail(tr("云端请求失败（%1）；%2 部分结果不可复制。").arg(code, cloudFailureHint(code)), true);
    });
    if (QSystemTrayIcon::isSystemTrayAvailable()) {
        auto *tray = new QSystemTrayIcon(applicationIcon(), this);
        auto *trayMenu = new QMenu(&window_);
        trayMenu->addAction(tr("设置"), this, [this] { showSettings(); });
        trayMenu->addAction(tr("恢复当前结果"), this, &Controller::restoreResult);
        trayMenu->addAction(tr("关闭划词"), this, [this] {
            captureEnabled_ = false;
            enabled_->setChecked(false);
            settings_.setValue("capture/enabled", false);
            settings_.sync();
            updatePolicy();
        });
        trayMenu->addAction(tr("退出"), qApp, &QApplication::quit);
        tray->setContextMenu(trayMenu);
        tray->setToolTip(tr("AI 划词 · 开发基线"));
        connect(tray, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) { if (reason == QSystemTrayIcon::Trigger) showSettings(); });
        tray->show();
    }
    handshake_.setSingleShot(true);
    agentRestart_.setSingleShot(true);
    agentRestart_.setInterval(1000);
    connect(&agentRestart_, &QTimer::timeout, this, &Controller::startAgent);
    recovery_.setInterval(3000);
    connect(&recovery_, &QTimer::timeout, this, [this] {
        if (captureEnabled_ && !generation_.isEmpty()) updatePolicy();
    });
    connect(&handshake_, &QTimer::timeout, this, [this] {
        Log::write(Log::Level::Error, "agent.handshake.failed", {{"code", "HANDSHAKE_TIMEOUT"}});
        agentUnavailable();
        snapshot_ = {};
        generation_.clear();
        agent_.kill();
        scheduleAgentRestart();
    });
#ifdef SELECTION_TESTING
    if (!qEnvironmentVariableIsSet("AI_SELECTION_SYNTHETIC_SESSION")) startAgent();
#else
    startAgent();
#endif
}
Controller::~Controller()
{
    qApp->removeEventFilter(this);
    stopping_ = true;
    agentRestart_.stop();
    dismiss();
    if (channel_ && !generation_.isEmpty()) channel_->send(envelope("Shutdown", generation_));
    if (!agent_.waitForFinished(1500)) { agent_.kill(); agent_.waitForFinished(1500); }
}
void Controller::showSettings(SettingsPage page)
{
    if (!writeTransaction_.isEmpty()) return;
    if (!window_.isVisible()) hideApiKey();
    if (!window_.isVisible() && settingsNavigation_->currentRow() == int(SettingsPage::Skills)
        && page == SettingsPage::Skills) startSkillsPageTiming();
    settingsNavigation_->setCurrentRow(int(page));
    Log::write(Log::Level::Debug, "settings.open");
    window_.show();
    window_.raise();
    window_.activateWindow();
    if (!featureSettings_) skillsPrewarm_.start(0);
}
void Controller::startSkillsPageTiming()
{
    ++skillsPageRevision_;
    skillsPageSelected_ = true;
    skillsPagePainted_ = false;
    skillsPageReady_ = false;
    skillsPageTimer_.start();
    Log::write(Log::Level::Debug, "settings.page.selected", {{"code", "SKILLS"}});
}
QString Controller::cloudPhaseLabel(const QString &phase) const
{
    if (phase == "validated") return tr("配置校验通过");
    if (phase == "request_started") return tr("正在连接服务");
    if (phase == "response_headers") return tr("已收到响应头");
    if (phase == "streaming") return tr("正在接收模型输出");
    if (phase == "completed") return tr("测试完成");
    if (phase == "failed") return tr("测试失败");
    return tr("处理中");
}
QString Controller::cloudFailureHint(const QString &code) const
{
    if (code == "CLOUD_DNS_FAILED")
        return tr("服务域名解析失败，请检查接口域名、DNS 或所需的代理/VPN；尚未连接服务，Key、模型和余额尚未验证。");
    if (code == "CLOUD_PROXY_FAILED")
        return tr("代理连接或认证失败，请检查桌面会话的代理设置；Key、模型和余额尚未验证。");
    if (code == "CLOUD_TLS_FAILED")
        return tr("TLS 安全连接失败，请检查服务证书、系统时间或代理；不要关闭证书校验。");
    if (code == "CLOUD_CONNECTION_REFUSED")
        return tr("服务器拒绝连接，请检查服务地址、端口和防火墙。");
    if (code == "CLOUD_NETWORK_TIMEOUT")
        return tr("连接超时，请检查服务状态、网络和代理后重试。");
    if (code == "TASK_TIMEOUT") return tr("请求处理超时，服务可能未及时完成生成；请稍后重试。");
    if (code == "CLOUD_UNAVAILABLE")
        return tr("网络连接中断或服务不可达，请检查网络、代理和服务状态；不能据此判断 Key、模型或余额有误。");
    if (code == "AUTH_FAILED") return tr("服务拒绝认证，请检查已保存的 Key 及其访问权限。");
    if (code == "RATE_OR_QUOTA_LIMIT") return tr("请求频率或额度受限，请稍后重试或检查服务配额。");
    if (code == "CONFIG_INVALID") return tr("配置无效，请检查 HTTPS Responses 接口、模型名称和已保存的 Key。");
    return tr("服务未完成请求，请检查服务状态及模型配置。");
}
FeatureSettings *Controller::ensureFeatureSettings()
{
    if (featureSettings_) return featureSettings_;
    QElapsedTimer elapsed;
    elapsed.start();
    Log::write(Log::Level::Info, "settings.skills.init.start");
    auto *features = new FeatureSettings(preferences_, skillsLayout_->parentWidget());
    features->setEnabled(!diagnosticOnly_);
    featureSettings_ = features;
    if (skillsPlaceholder_) delete skillsPlaceholder_;
    skillsLayout_->insertWidget(1, features);
    auto *privacyCard = features->findChild<QWidget *>("privacySettingsCard");
    privacyLayout_->insertWidget(1, privacyCard);
    privacyCard->setEnabled(!diagnosticOnly_);
    features->findChild<QPushButton *>("saveFeatureSettings")->setToolTip(tr("立即保存技能和隐私设置；取消不会撤销。"));
    connect(features, &FeatureSettings::saveRequested, this, [this, features] {
        const auto next = features->preferences();
        const auto error = next.validate();
        if (!error.isEmpty()) {
            status_->setText(tr("未保存划词设置（%1）：默认菜单须恰好 4 项且不重复；模板须为 1–4000 字符。").arg(error));
            features->showFeedback(status_->text());
            return;
        }
        dismiss();
        QVariantMap previousValues;
        for (const auto &key : settings_.allKeys()) previousValues.insert(key, settings_.value(key));
        QSettings destination(settings_.fileName(), settings_.format());
        if (!next.save(destination)) {
            for (const auto &key : settings_.allKeys()) if (!previousValues.contains(key)) settings_.remove(key);
            for (auto entry = previousValues.begin(); entry != previousValues.end(); ++entry) settings_.setValue(entry.key(), entry.value());
            status_->setText(tr("保存划词功能设置失败。"));
            features->showFeedback(status_->text());
            settingsFeedback_->setText(status_->text());
            return;
        }
        preferences_ = next;
        updatePolicy();
        status_->setText(tr("划词功能设置已保存，下次划词生效。"));
        features->showFeedback(status_->text());
        settingsFeedback_->setText(status_->text());
    });
    wrapSettingsToggles(features);
    wrapSettingsToggles(privacyCard);
    Log::write(Log::Level::Info, "settings.skills.init.completed", {{"elapsed_ms", elapsed.elapsed()}});
    return features;
}
void Controller::restoreResult()
{
    if (!writeTransaction_.isEmpty()) return;
    if (!result_ || snapshot_.isEmpty()) { status_->setText(tr("没有可恢复的当前结果，请重新划词。")); return; }
    if (!result_->isVisible() || result_->isMinimized()) result_->showNormal();
    if (!QGuiApplication::screenAt(result_->frameGeometry().center())) place(result_, QCursor::pos());
    result_->raise();
    result_->activateWindow();
    syncInternalWindows();
}
void Controller::syncInternalWindows()
{
    if (!channel_ || generation_.isEmpty()) return;
    QJsonArray windows;
    for (auto *widget : QApplication::topLevelWidgets()) {
        if (widget->isVisible() && widget->testAttribute(Qt::WA_WState_Created)) windows.append(double(widget->winId()));
    }
    channel_->send(envelope("InternalWindows", generation_, {{"windows", windows}}));
}
void Controller::setLogLevel(Log::Level level)
{
    if (auto *control = window_.findChild<QComboBox *>("diagnosticLogLevel")) {
        const QSignalBlocker blocker(control);
        control->setCurrentIndex(control->findData(Log::levelName(level)));
    }
    if (level == Log::Level::Off) Log::write(Log::Level::Info, "logging.disabled");
    Log::setLevel(level);
    Log::write(Log::Level::Info, "logging.enabled");
    if (channel_ && !generation_.isEmpty())
        channel_->send(envelope("LoggingUpdate", generation_, {{"level", Log::levelName(level)}}));
}
void Controller::ensureAgent()
{
    if (stopping_ || agent_.state() != QProcess::NotRunning) return;
    agentRestart_.stop();
    agentRestartAttempts_ = 0;
    agentRestartWindow_.restart();
    startAgent();
}
void Controller::scheduleAgentRestart()
{
    if (stopping_ || agentRestart_.isActive()) return;
    if (!agentRestartWindow_.isValid() || agentRestartWindow_.elapsed() >= 30000) {
        agentRestartWindow_.restart();
        agentRestartAttempts_ = 0;
    }
    if (agentRestartAttempts_ >= 3) {
        Log::write(Log::Level::Error, "agent.restart.failed", {{"code", "RESTART_LIMIT"}});
        status_->setText(tr("选区代理多次启动失败；请检查安装后重新打开应用。"));
        return;
    }
    ++agentRestartAttempts_;
    Log::write(Log::Level::Info, "agent.restart.scheduled", {{"attempt", agentRestartAttempts_}});
    status_->setText(tr("选区代理连接中断，正在自动恢复…"));
    agentRestart_.start();
}
void Controller::startAgent()
{
    if (stopping_ || agent_.state() != QProcess::NotRunning) return;
    agentRestart_.stop();
    disconnect(&agent_, nullptr, this, nullptr);
    if (channel_) {
        disconnect(channel_, nullptr, this, nullptr);
        delete channel_;
        channel_ = nullptr;
    }
    generation_.clear();
    Log::write(Log::Level::Info, "agent.launch");
    int descriptors[2];
    if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, descriptors) != 0) { Log::write(Log::Level::Error, "agent.launch.failed", {{"code", "IPC_SOCKETPAIR_FAILED"}}); status_->setText("IPC_SOCKETPAIR_FAILED"); scheduleAgentRestart(); return; }
    const int parentDescriptor = descriptors[0];
    const int childDescriptor = descriptors[1];
    agent_.setProgram(QCoreApplication::applicationDirPath() + "/ai-selection-agent");
    QStringList arguments = {"--ipc-fd", QString::number(childDescriptor), "--log-level", Log::levelName(Log::level()),
                             "--selection-backend", selectionBackend_};
    if (diagnosticOnly_) arguments << "--diagnostic-only";
    if (uosCompatibilityExperiment_) arguments << "--uos-compat-experiment";
    agent_.setArguments(arguments);
    agent_.setChildProcessModifier([parentDescriptor, childDescriptor] {
        close(parentDescriptor);
        if (fcntl(childDescriptor, F_SETFD, 0) < 0) _exit(127);
    });
    agent_.setStandardOutputFile(QProcess::nullDevice());
    agent_.setProcessChannelMode(QProcess::ForwardedErrorChannel);
    agentUnavailableHandled_ = false;
    connect(&agent_, &QProcess::finished, this, [this](int exitCode, QProcess::ExitStatus exitStatus) {
        Log::write(stopping_ ? Log::Level::Info : Log::Level::Error, "agent.exited", {{"exit_code", exitCode}, {"exit_status", int(exitStatus)}});
        if (stopping_) return;
        handshake_.stop();
        agentUnavailable();
        generation_.clear();
        snapshot_ = {};
        pendingCandidate_.clear();
        pendingCaptureRoute_.clear();
        scheduleAgentRestart();
    });
    connect(&agent_, &QProcess::started, this, [this, childDescriptor] {
        Log::write(Log::Level::Info, "agent.started");
        close(childDescriptor);
        channel_->send(envelope("Hello", {}));
    });
    connect(&agent_, &QProcess::errorOccurred, this, [this, childDescriptor](QProcess::ProcessError error) {
        Log::write(Log::Level::Error, "agent.process.failed", {{"code", "AGENT_PROCESS_ERROR"}, {"exit_status", int(error)}});
        if (error == QProcess::FailedToStart) {
            close(childDescriptor);
            handshake_.stop();
            agentUnavailable();
            snapshot_ = {};
            scheduleAgentRestart();
        }
    });
    channel_ = new Channel(parentDescriptor, this);
    connect(channel_, &Channel::messageReceived, this, &Controller::message);
    connect(channel_, &Channel::failed, this, [this](const QString &code) {
        if (stopping_) return;
        agentUnavailable();
        generation_.clear();
        snapshot_ = {};
        status_->setText(code);
        if (agent_.state() != QProcess::NotRunning) agent_.kill();
        scheduleAgentRestart();
    });
    agent_.start();
    handshake_.start(5000);
}
void Controller::message(const QJsonObject &message)
{
    const auto type = message.value("type").toString();
    const auto payload = message.value("payload").toObject();
    if (type == "Hello") {
        if (!generation_.isEmpty()) return;
        generation_ = message.value("agent_generation").toString();
        handshake_.stop();
        Log::write(Log::Level::Info, "agent.handshake.ready");
        setLogLevel(Log::level());
        status_->setText(tr("选区代理已连接；划词按当前开关运行，不读取现有选区。"));
        updatePolicy();
        syncInternalWindows();
        return;
    }
    if (message.value("agent_generation").toString() != generation_) return;
    if (type == "Candidate") {
        Log::write(Log::Level::Debug, "selection.candidate");
        if (payload.value("session_generation").toString() == session_) {
            writebackCapabilityClosed_ = true;
            fcitxAvailable_ = false;
            if (result_) result_->setWritebackAvailable(false);
            if (!result_) dismiss(false);
            pendingCandidate_ = payload.value("candidate_id").toString();
            pendingCaptureRoute_ = payload.value("capture_route").toString();
        }
    } else if (type == "SelectionReady") {
        if (!captureEnabled_ || payload.value("session_generation").toString() != session_
            || pendingCandidate_.isEmpty() || payload.value("candidate_id").toString() != pendingCandidate_
            || hidden_.contains(payload.value("executable").toString()) || !validSelection(payload.value("text").toString())) {
            Log::write(Log::Level::Debug, "selection.ready.ignored", {{"code", "SELECTION_POLICY_REJECTED"}}); return;
        }
        anchor(payload);
        Log::write(Log::Level::Debug, "selection.ready");
    } else if (type == "FcitxCapability") {
        if (!writebackCapabilityClosed_
            && payload.value("session_generation").toString() == session_
            && payload.value("selection_id") == snapshot_.value("selection_id")) {
            const bool compatibility = payload.value("compatibility").toBool()
                && snapshot_.value("capture_route").toString() == "wps-writer-primary";
            fcitxCompatibility_ = compatibility;
            fcitxAvailable_ = !uosCompatibilityExperiment_
                && (!snapshot_.value("read_only").toBool() || compatibility)
                && payload.value("available").toBool() && writebackEnabled_;
            if (result_) result_->setWritebackAvailable(fcitxAvailable_ && (effectiveSelection_.isEmpty()
                || effectiveSelection_ == snapshot_.value("text").toString()));
        }
    } else if (type == "FcitxOutcome") {
        if (!writeTransaction_.isEmpty() && payload.value("transaction_id").toString() == writeTransaction_) {
            const auto code = payload.value("code").toString();
            Log::write(Log::Level::Info, "writeback.result", {{"code", code}});
            finishWriteback(code == "COMMIT_SENT"
                ? fcitxCompatibility_
                    ? tr("已通过Fcitx提交，请检查 WPS 中的提交位置；可能替换选区或插入，不代表编辑成功确认。")
                    : tr("已通过Fcitx提交，请检查原输入框；应用可能替换选区或插入，不代表编辑成功确认。")
                : code == "OUTCOME_UNKNOWN" ? tr("写回结果无法确认，请检查原应用；不会自动重试。")
                : tr("未提交写回（%1），请重新划词或复制结果。").arg(code));
        }
    } else if (type == "SelectionRejected") {
        if (payload.value("session_generation").toString() == session_ && payload.value("candidate_id").toString() == pendingCandidate_) {
            Log::write(Log::Level::Debug, "selection.rejected", {{"code", payload.value("error")}});
            pendingCandidate_.clear();
            pendingCaptureRoute_.clear();
            writebackCapabilityClosed_ = true;
            status_->setText(tr("本次未获得安全可读选区（%1）").arg(payload.value("error").toString()));
            if (payload.value("error").toString() == "SELECTION_TOO_LONG")
                QToolTip::showText(QCursor::pos(), tr("选区超过 20000 字符或安全读取上限，请缩小选区。"), nullptr, {}, 3500);
        }
    } else if (type == "LockState") {
        Log::write(Log::Level::Debug, "session.lock", {{"known", payload.value("known").toBool()}, {"locked", payload.value("locked").toBool(true)}});
        const bool safe = payload.value("known").toBool() && !payload.value("locked").toBool(true);
        if (!safe) {
            recovery_.stop();
            dismiss();
            connectionTest_.cancel();
            status_->setText(tr("会话锁定或锁屏状态未知，划词已暂停；安全解锁后自动恢复。"));
        } else updatePolicy();
    } else if (type == "PolicyAck" && payload.value("session_generation").toString() == session_) {
        Log::write(Log::Level::Debug, "capture.policy.ack", {{"enabled", payload.value("enabled").toBool()}});
        if (captureEnabled_ && !payload.value("enabled").toBool()) {
            if (payload.value("lock_known").toBool() && !payload.value("locked").toBool(true)) recovery_.start();
            status_->setText(tr("当前会话未满足安全取词条件，划词暂停。"));
        } else {
            recovery_.stop();
            status_->setText(captureEnabled_ ? tr("划词已启用；请用鼠标重新选中文字。") : tr("划词已暂停；可随时勾选启用。"));
        }
    } else if (type == "SessionLocked") {
        if (payload.value("session_generation").toString() == session_) dismiss(false);
    } else if (type == "OverlayDismissed") {
        if (payload.value("session_generation").toString() == session_) {
            Log::write(Log::Level::Debug, "selection.overlay.dismissed");
            dismiss(false);
        }
    } else if (type == "TargetInvalidated" || type == "OutsideClick") {
        if (payload.value("session_generation").toString() == session_) {
            writebackCapabilityClosed_ = true;
            fcitxAvailable_ = false;
            if (result_) result_->setWritebackAvailable(false);
            if (!writeTransaction_.isEmpty() && !writeDispatched_) {
                if (channel_ && !generation_.isEmpty()) channel_->send(envelope("CancelFcitx", generation_,
                    {{"session_generation", session_}, {"selection_id", snapshot_.value("selection_id")}}));
                finishWriteback(tr("写回前目标已变化，未提交；请重新划词或复制结果。"));
            }
            pendingCandidate_.clear();
            pendingCaptureRoute_.clear();
            if (!result_) dismiss(false);
        }
    } else if (type == "Capabilities") {
        if (payload.contains("error") || (payload.contains("atspi") && !payload.value("atspi").toBool())) {
            if (payload.value("error").toString() == "DDE_MONITOR_UNAVAILABLE" || payload.value("error").toString() == "DDE_MONITOR_INVALID_AREA") recovery_.start();
            status_->setText(payload.contains("atspi") && !payload.value("atspi").toBool()
                ? tr("AT-SPI 不可用，兼容取词仍可能可用。") : payload.value("error").toString());
        } else if (payload.value("atspi").toBool() && !uosCompatibilityExperiment_
            && (pendingCandidate_.isEmpty() || pendingCaptureRoute_ != "wps-writer-primary")
            && snapshot_.value("capture_route").toString() != "wps-writer-primary") updatePolicy();
    }
}
void Controller::updatePolicy()
{
    if (!writebackTerminal_ || !result_) dismiss();
    session_ = newId();
    if (channel_ && !generation_.isEmpty()) channel_->send(envelope("PolicyUpdate", generation_, {
        {"enabled", captureEnabled_}, {"primary_compatibility", preferences_.primaryCompatibility},
        {"fcitx_writeback", !uosCompatibilityExperiment_ && writebackEnabled_},
        {"hidden_executables", QJsonArray::fromStringList(hidden_)}, {"session_generation", session_}}));
}
void Controller::dismiss(bool cancelCapture)
{
    if (channel_ && !generation_.isEmpty() && !snapshot_.isEmpty())
        channel_->send(envelope("CancelFcitx", generation_, {{"session_generation", session_},
            {"selection_id", snapshot_.value("selection_id")}}));
    writebackCapabilityClosed_ = true;
    writebackTerminal_ = false;
    writeDispatch_.stop();
    writeTimeout_.stop();
    writeTransaction_.clear();
    writeDispatched_ = false;
    fcitxCompatibility_ = false;
    pendingWriteText_.clear();
    pendingWriteSelection_.clear();
    pendingWriteSession_.clear();
    fcitxAvailable_ = false;
    if (cancelCapture && channel_ && !generation_.isEmpty() && !pendingCandidate_.isEmpty())
        channel_->send(envelope("CancelRead", generation_, {{"candidate_id", pendingCandidate_}, {"session_generation", session_}}));
    pendingCandidate_.clear();
    pendingCaptureRoute_.clear();
    provider_.cancel();
    cloud_.cancel();
    for (auto *widget : QList<QWidget *>{anchor_.data(), menu_.data(), result_.data()}) {
        if (widget) { widget->hide(); widget->deleteLater(); }
    }
    anchor_ = nullptr;
    menu_ = nullptr;
    result_ = nullptr;
    snapshot_ = {};
    conversation_.reset();
    effectiveSelection_.clear();
    selectionConfirmed_ = false;
}
void Controller::anchor(const QJsonObject &snapshot)
{
    dismiss(false);
    writebackCapabilityClosed_ = false;
    writebackTerminal_ = false;
    snapshot_ = snapshot;
    auto *button = new SelectionAnchor;
    button->setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus);
    button->setAttribute(Qt::WA_ShowWithoutActivating);
    button->setFocusPolicy(Qt::NoFocus);
    button->setAccessibleName(tr("打开 AI 划词菜单"));
    anchor_ = button;
    connect(button, &QPushButton::clicked, this, &Controller::menu);
    place(button, QCursor::pos() + QPoint(10, 12));
    button->show();
}
void Controller::menu()
{
    if (menu_) {
        menu_->hide();
        menu_->deleteLater();
        menu_ = nullptr;
        return;
    }
    auto *panel = new SelectionMenu(nullptr, preferences_);
    menu_ = panel;
    panel->attachAnchor(anchor_);
    connect(panel, &SelectionMenu::skillRequested, this, &Controller::generate);
    connect(panel, &SelectionMenu::hideSourceRequested, this, &Controller::hideSource);
    connect(panel, &SelectionMenu::settingsRequested, this, [this] { dismiss(); showSettings(); });
    connect(panel, &SelectionMenu::dismissRequested, this, [this] { dismiss(); });
    const auto position = anchor_ ? anchor_->pos() : QCursor::pos();
    auto *screen = QGuiApplication::screenAt(position);
    if (!screen) screen = QGuiApplication::primaryScreen();
    if (!screen) { dismiss(); return; }
    QRect sourceBounds;
    const auto sourceId = WId(snapshot_.value("source_window").toDouble());
    if (sourceId) {
        QScopedPointer<QWindow> source(QWindow::fromWinId(sourceId));
        if (source) sourceBounds = source->geometry();
    }
    panel->openAt(position, screen->availableGeometry(), sourceBounds);
}
void Controller::generate(const QString &skill)
{
    Log::write(Log::Level::Debug, "generation.open");
    provider_.cancel();
    cloud_.cancel();
    conversation_.reset();
    selectionConfirmed_ = false;
    effectiveSelection_.clear();
    for (auto *widget : QList<QWidget *>{menu_.data(), anchor_.data(), result_.data()}) {
        if (widget) { widget->hide(); widget->deleteLater(); }
    }
    menu_ = nullptr;
    anchor_ = nullptr;
    result_ = nullptr;
    auto *panel = new ResultPanel(skill, snapshot_.value("text").toString(), preferences_);
    result_ = panel;
    panel->setCompatibilityNotice(snapshot_.value("capture_method").toString() == "primary-compat");
    panel->setWritebackAvailable(fcitxAvailable_);
    connect(panel, &ResultPanel::writebackRequested, this, &Controller::writeback);
    connect(panel, &ResultPanel::questionRequested, this, [this](const QString &question) { request(QStringLiteral("问 AI"), question); });
    connect(panel, &ResultPanel::taskRequested, this, [this](const QString &nextSkill) {
        if (conversation_.active() || !writeTransaction_.isEmpty()) return;
        conversation_.reset(effectiveSelection_);
        if (nextSkill != "问 AI") request(nextSkill);
    });
    connect(panel, &ResultPanel::regenerateRequested, this, [this] {
        if (result_) request(result_->skill(), {}, conversation_.canRegenerate());
    });
    connect(panel, &ResultPanel::stopRequested, this, [this] {
        provider_.cancel();
        cloud_.cancel();
        conversation_.cancel();
        if (result_) result_->fail(tr("已停止生成，部分结果不可复制；可以重试或继续提问。"), conversation_.canRegenerate());
    });
    connect(panel, &ResultPanel::settingsRequested, this, [this] { showSettings(SettingsPage::Model); });
    connect(panel, &ResultPanel::dismissRequested, this, [this] { dismiss(); });
    place(panel, QCursor::pos());
    panel->show();
    if (skill != "问 AI") request(skill);
}
void Controller::request(const QString &skill, const QString &question, bool regenerate)
{
    if (!result_ || conversation_.active() || !writeTransaction_.isEmpty()) return;
    if (diagnosticOnly_ || uosCompatibilityExperiment_) { result_->fail(tr("诊断模式禁止模型请求。"), false); return; }
    if (snapshot_.value("capture_method").toString() == "primary-compat") {
        if (!preferences_.primaryCompatibility) {
            result_->fail(tr("兼容取词已关闭，请重新选择文本。"), false);
            return;
        }
    }
    const auto original = snapshot_.value("text").toString();
    if (!selectionConfirmed_) {
        effectiveSelection_ = original;
        if (original.toUcs4().size() > NormalCharacters) {
            const QPointer<ResultPanel> panel = result_;
            const auto answer = QMessageBox::question(result_, tr("选区较长"), tr("本次会话仅处理前 5000 字符，不提供回写。是否继续？"));
            if (!panel || result_ != panel) return;
            if (answer != QMessageBox::Yes) { result_->fail(tr("未发送选区；可缩小选区或重试。"), skill != "问 AI"); return; }
            effectiveSelection_ = QString::fromStdU32String(original.toStdU32String().substr(0, NormalCharacters));
        }
        conversation_.reset(effectiveSelection_);
        selectionConfirmed_ = true;
    }
    auto taskPreferences = preferences_;
    taskPreferences.translationTarget = result_->translationTarget();
    taskPreferences.polishTone = result_->polishTone();
    const auto error = conversation_.prepare(skill, question, regenerate, taskPreferences.instruction(skill));
    if (!error.isEmpty()) {
        Log::write(Log::Level::Error, "conversation.rejected", {{"code", error}});
        result_->fail(tr("未发送请求（%1）：问题须为 1–2000 字符；会话最多 20 轮、请求上下文最多 64 KiB，达到上限请重新划词。").arg(error), conversation_.canRegenerate());
        return;
    }
    const bool cloudMode = settings_.value("ai/mode", DefaultModelMode).toString() != "local";
    if ((cloudMode && !preferences_.cloudUploads) || (preferences_.blockSensitive
        && (snapshot_.value("privacy").toString() != "Normal" || !conversation_.cloudAllowed()))) {
        conversation_.cancel();
        result_->fail(tr("隐私设置禁止本次模型请求；可在更多设置中调整上传或敏感文本策略。"), true);
        return;
    }
    if (cloudMode && (snapshot_.value("privacy").toString() == "LocalOnly"
        || !cloudTextAllowed(original, question) || !conversation_.cloudAllowed())) {
        conversation_.cancel();
        result_->fail(tr("检测到可能的密钥/敏感材料，禁止发送云端；可切换本地模式。"), true);
        return;
    }
    if (cloudMode && credentialsPending_) {
        conversation_.cancel();
        result_->fail(tr("正在读取模型凭据，请稍后重试。"), true);
        return;
    }
    if (cloudMode && cloudKey_.isEmpty()) {
        conversation_.cancel();
        result_->fail(tr("尚未配置云端 API Key；请在模型设置填写并保存。"), true);
        return;
    }
    if (cloudMode && preferences_.confirmCloud) {
        const QPointer<ResultPanel> panel = result_;
        const auto answer = QMessageBox::question(result_, tr("确认云端上传"),
            tr("本次将向已配置的云端模型发送选区、问题、技能模板和本次会话问答，可能产生费用。是否继续？"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (!panel || result_ != panel || !conversation_.active()) return;
        if (answer != QMessageBox::Yes) {
            conversation_.cancel();
            result_->fail(tr("已取消云端上传，未发送请求。"), true);
            return;
        }
    }
    result_->setWritebackAvailable(fcitxAvailable_ && effectiveSelection_ == original);
    result_->begin(conversation_.historyText(skillLabel), cloudMode ? tr("正在请求云端模型 · 部分结果不可复制…") : tr("正在请求本地模型 · 部分结果不可复制…"), conversation_.skill());
    if (cloudMode) cloud_.start(QUrl(settings_.value("cloud/endpoint", DefaultCloudEndpoint).toString()),
        settings_.value("cloud/model", DefaultCloudModel).toString(), cloudKey_, conversation_.messages());
    else provider_.start(QUrl(settings_.value("local/endpoint", "http://127.0.0.1:11434/api/chat").toString()), settings_.value("local/model").toString(), conversation_.messages());
}
void Controller::writeback(const QString &text)
{
    const bool compatibility = fcitxCompatibility_
        && snapshot_.value("capture_route").toString() == "wps-writer-primary";
    if (!result_ || diagnosticOnly_ || uosCompatibilityExperiment_
        || (snapshot_.value("read_only").toBool() && !compatibility)
        || !fcitxAvailable_ || !writebackEnabled_
        || !writeTransaction_.isEmpty() || conversation_.active() || !channel_ || generation_.isEmpty()
        || text.isEmpty() || text.toUtf8().size() > MaximumOutputBytes
        || effectiveSelection_ != snapshot_.value("text").toString()) return;
    const QPointer<ResultPanel> panel = result_;
    const auto selection = snapshot_.value("selection_id");
    const auto session = session_;
    const bool restoreHost = applicationOwnsActiveWindow();
    writebackCapabilityClosed_ = true;
    writeTransaction_ = newId();
    writeDispatched_ = false;
    pendingWriteText_ = text;
    pendingWriteSelection_ = selection.toString();
    pendingWriteSession_ = session;
    panel->setWritebackPending(true);
    const auto hostId = WId(snapshot_.value("source_window").toDouble());
    panel->hide();
    const bool requested = restoreHost && requestHostActivation(hostId);
    Log::write(Log::Level::Debug, "writeback.focus.request", {{"success", requested}});
    writeDispatch_.start(200);
}
void Controller::finishWriteback(const QString &status)
{
    writebackCapabilityClosed_ = true;
    writebackTerminal_ = true;
    writeDispatch_.stop();
    writeTimeout_.stop();
    writeTransaction_.clear();
    pendingWriteText_.clear();
    pendingWriteSelection_.clear();
    pendingWriteSession_.clear();
    writeDispatched_ = false;
    fcitxAvailable_ = false;
    fcitxCompatibility_ = false;
    if (result_) {
        result_->writebackFinished(status);
        result_->showNormal();
    }
}
void Controller::agentUnavailable()
{
    if (agentUnavailableHandled_) return;
    agentUnavailableHandled_ = true;
    if (writeTransaction_.isEmpty() && writebackTerminal_) {
        provider_.cancel();
        cloud_.cancel();
        conversation_.cancel();
        return;
    }
    if (writeTransaction_.isEmpty()) { dismiss(); return; }
    finishWriteback(writeDispatched_
        ? tr("写回结果无法确认，请检查原应用；不会自动重试。")
        : tr("写回条件已失效或连接不可用，未提交；请重新划词或复制结果。"));
    provider_.cancel();
    cloud_.cancel();
    conversation_.cancel();
}
bool Controller::save()
{
    hideApiKey();
    saveSucceeded_ = false;
    pendingConfiguration_ = {};
    Log::write(Log::Level::Info, "settings.save.start", {{"mode", mode_->currentData().toString()}});
    if (diagnosticOnly_ || uosCompatibilityExperiment_) { modelStatus_->setText(tr("诊断模式不能保存模型配置。")); return false; }
    modelStatus_->setText(tr("正在保存模型配置…"));
    if (mode_->currentData().toString() == "local" && !validLoopbackEndpoint(QUrl(endpoint_->text()))) {
        Log::write(Log::Level::Error, "settings.save.rejected", {{"code", "LOCAL_ENDPOINT_INVALID"}});
        modelStatus_->setText(tr("本地模式仅接受 http://127.0.0.1:端口/api/chat 或 [::1]；配置未保存。"));
        return false;
    }
    if (mode_->currentData().toString() == "cloud" || !keyInput_->text().trimmed().isEmpty()) {
        const auto error = cloudEndpointError(QUrl(cloudEndpoint_->text().trimmed(), QUrl::StrictMode));
        QString explanation;
        if (error == "ENDPOINT_EMPTY") explanation = tr("云端地址为空，请填写完整 Responses 接口地址。");
        else if (error == "ENDPOINT_INVALID") explanation = tr("云端地址格式无效，请检查空格、端口和 URL 格式。");
        else if (error == "ENDPOINT_HTTPS_REQUIRED") explanation = tr("云端地址必须以 https:// 开头，不能使用 http:// 或省略协议。");
        else if (error == "ENDPOINT_HOST_REQUIRED") explanation = tr("云端地址缺少服务器域名。");
        else if (error == "ENDPOINT_CREDENTIALS_FORBIDDEN") explanation = tr("云端地址不能包含用户名或密码；Key 请填在 API Key 输入框。");
        else if (error == "ENDPOINT_QUERY_FORBIDDEN") explanation = tr("云端地址不能包含 ? 查询参数；Key 请填在 API Key 输入框。");
        else if (error == "ENDPOINT_FRAGMENT_FORBIDDEN") explanation = tr("云端地址不能包含 # 片段。");
        else if (error == "ENDPOINT_PORT_INVALID") explanation = tr("云端地址端口无效。");
        else if (error == "ENDPOINT_RESPONSES_REQUIRED") explanation = tr("云端地址必须以 /responses 结尾；不能只填网站首页、/v1 或 /chat/completions。默认示例：https://api.openai.com/v1/responses。请确认服务支持 Responses 协议。");
        if (!error.isEmpty()) {
            Log::write(Log::Level::Error, "settings.save.rejected", {{"code", error}});
            modelStatus_->setText(tr("未保存（%1）：%2").arg(error, explanation));
            cloudEndpoint_->setFocus();
            return false;
        }
        if (cloudModel_->text().trimmed().isEmpty()) {
            Log::write(Log::Level::Error, "settings.save.rejected", {{"code", "MODEL_EMPTY"}});
            modelStatus_->setText(tr("未保存（MODEL_EMPTY）：云端模型名不能为空，请填写服务支持的模型名，例如 gpt-5-mini。"));
            cloudModel_->setFocus();
            return false;
        }
    }
    const auto previous = QUrl(settings_.value("cloud/endpoint", DefaultCloudEndpoint).toString());
    const auto next = QUrl(cloudEndpoint_->text().trimmed());
    if (previous != next && !cloudKey_.isEmpty() && keyInput_->text().trimmed().isEmpty()) {
        Log::write(Log::Level::Error, "settings.save.rejected", {{"code", "ENDPOINT_KEY_REQUIRED"}});
        modelStatus_->setText(tr("云端地址已改变，请重新填写该服务的 Key，避免把旧凭据发给其他服务。")); return false;
    }
    if (keyInput_->text().contains('\n') || keyInput_->text().contains('\r')) {
        Log::write(Log::Level::Error, "settings.save.rejected", {{"code", "KEY_INVALID"}});
        modelStatus_->setText(tr("API Key 不能包含换行。")); return false;
    }
    credentialChangedForSave_ = !keyInput_->text().trimmed().isEmpty();
    pendingConfiguration_ = {{"ai/mode", mode_->currentData().toString()}, {"cloud/endpoint", next.toString()},
        {"cloud/model", cloudModel_->text().trimmed()}, {"local/endpoint", endpoint_->text()}, {"local/model", model_->text().trimmed()}};
    if (applyingDraft_) {
        pendingConfiguration_.insert("capture/enabled", enabled_->isChecked());
        pendingConfiguration_.insert("writeback/fcitxEnabled", fcitxWriteback_->isChecked());
        pendingConfiguration_.insert("ui/language", language_->currentData().toString());
        QStringList hiddenDraft;
        for (int row = 0; row < hiddenList_->count(); ++row) hiddenDraft << hiddenList_->item(row)->data(Qt::UserRole).toString();
        pendingConfiguration_.insert("hidden/executables", QJsonArray::fromStringList(hiddenDraft));
    }
    dismiss();
    connectionTest_.cancel();
    if (!keyInput_->text().trimmed().isEmpty()) {
        pendingKey_ = keyInput_->text().trimmed();
        clearingKey_ = false;
        save_->setEnabled(false);
        credentials_.save(pendingKey_, next.toString());
    } else applySettings();
    return saveSucceeded_;
}
void Controller::applySettings()
{
    QVariantMap previousValues;
    for (const auto &key : settings_.allKeys()) previousValues.insert(key, settings_.value(key));
    QSettings destination(settings_.fileName(), settings_.format());
    for (auto entry = pendingConfiguration_.begin(); entry != pendingConfiguration_.end(); ++entry)
        destination.setValue(entry.key(), entry.value().toVariant());
    const bool preferencesSaved = !applyingDraft_ || pendingPreferences_.save(destination);
    destination.sync();
    if (!diagnosticOnly_ && !uosCompatibilityExperiment_ && destination.status() == QSettings::NoError && preferencesSaved && cloudKey_.isEmpty())
        credentials_.load(pendingConfiguration_.value("cloud/endpoint").toString());
    dismiss();
    Log::write(destination.status() == QSettings::NoError ? Log::Level::Info : Log::Level::Error,
        "settings.save.result", {{"success", destination.status() == QSettings::NoError},
        {"code", destination.status() == QSettings::NoError ? "OK" : "SETTINGS_WRITE_FAILED"}});
    modelStatus_->setText(destination.status() == QSettings::NoError
        ? mode_->currentData().toString() == "cloud" && cloudKey_.isEmpty() ? tr("配置已保存，但尚缺 API Key，云端暂不可用。")
            : tr("模型配置已保存，可以开始划词。") : tr("配置保存失败"));
    bool success = preferencesSaved && destination.status() == QSettings::NoError;
    if (!success) {
        for (const auto &key : settings_.allKeys()) if (!previousValues.contains(key)) settings_.remove(key);
        for (auto entry = previousValues.begin(); entry != previousValues.end(); ++entry) settings_.setValue(entry.key(), entry.value());
    }
    if (applyingDraft_ && success) {
        preferences_ = pendingPreferences_;
        hidden_.clear();
        for (const auto &entry : pendingConfiguration_.value("hidden/executables").toArray()) hidden_ << entry.toString();
        captureEnabled_ = !diagnosticOnly_ && pendingConfiguration_.value("capture/enabled").toBool();
        writebackEnabled_ = pendingConfiguration_.value("writeback/fcitxEnabled").toBool();
        updatePolicy();
        if (autostart_->isChecked() != autostartEnabled() && !setAutostartEnabled(autostart_->isChecked())) {
            success = false;
            settingsFeedback_->setText(tr("其他配置已保存，但自启动设置保存失败；请检查权限后重试。"));
        } else settingsFeedback_->setText(tr("设置已应用；界面语言变更需重启后生效。"));
    }
    if (!success) {
        if (destination.status() != QSettings::NoError && credentialChangedForSave_) {
            cloudKey_.clear();
            settingsFeedback_->setText(tr("配置写入失败；凭据或部分配置可能已保存，请检查权限后重试。"));
        } else if (destination.status() != QSettings::NoError) {
            settingsFeedback_->setText(tr("配置写入失败；原有凭据未变更，请检查权限后重试。"));
        }
        closeAfterSave_ = false;
    }
    const bool close = applyingDraft_ && success && closeAfterSave_;
    saveSucceeded_ = success;
    applyingDraft_ = false;
    closeAfterSave_ = false;
    credentialChangedForSave_ = false;
    pendingConfiguration_ = {};
    if (close) window_.hide();
}
void Controller::hideApiKey()
{
    if (savedKeyPreview_) keyInput_->clear();
    savedKeyPreview_ = false;
    keyInput_->setEchoMode(QLineEdit::Password);
    keyVisibility_->setText(tr("显示"));
    keyVisibility_->setAccessibleName(tr("显示 API Key"));
}
void Controller::resetSettingsDraft()
{
    hideApiKey();
    pendingConfiguration_ = {};
    pendingKey_.clear();
    closeAfterSave_ = false;
    mode_->setCurrentIndex(settings_.value("ai/mode", DefaultModelMode).toString() == "local" ? 1 : 0);
    cloudEndpoint_->setText(settings_.value("cloud/endpoint", DefaultCloudEndpoint).toString());
    cloudModel_->setText(settings_.value("cloud/model", DefaultCloudModel).toString());
    endpoint_->setText(settings_.value("local/endpoint", "http://127.0.0.1:11434/api/chat").toString());
    model_->setText(settings_.value("local/model").toString());
    keyInput_->clear();
    modelStatus_->clear();
    settingsFeedback_->clear();
    applyingDraft_ = false;
    enabled_->setChecked(captureEnabled_);
    fcitxWriteback_->setChecked(writebackEnabled_);
    autostart_->setChecked(autostartEnabled());
    language_->setCurrentIndex(qMax(0, language_->findData(settings_.value("ui/language", "system"))));
    if (auto *features = featureSettings_.data()) {
        features->setPreferences(preferences_);
        features->showFeedback({});
    }
    hiddenList_->clear();
    for (const auto &executable : hidden_) addHiddenApplication(executable);
}
void Controller::saveSettingsDraft(bool closeAfterSave)
{
    if (diagnosticOnly_) {
        settingsFeedback_->setText(tr("诊断模式不能保存设置。"));
        return;
    }
    auto *features = ensureFeatureSettings();
    pendingPreferences_ = features->preferences();
    const auto error = pendingPreferences_.validate();
    if (!error.isEmpty()) {
        settingsFeedback_->setText(tr("划词设置未保存（%1），请检查技能数量和模板。" ).arg(error));
        window_.findChild<QListWidget *>("settingsNavigation")->setCurrentRow(2);
        return;
    }
    applyingDraft_ = true;
    closeAfterSave_ = closeAfterSave;
    if (!save() && applyingDraft_) {
        applyingDraft_ = false;
        closeAfterSave_ = false;
        settingsFeedback_->setText(tr("模型配置未保存，请检查模型配置页的错误提示。"));
        window_.findChild<QListWidget *>("settingsNavigation")->setCurrentRow(3);
    }
}
void Controller::hideSource()
{
    const auto executable = snapshot_.value("executable").toString();
    if (executable.isEmpty()) return;
    if (!hidden_.contains(executable)) { hidden_ << executable; addHiddenApplication(executable); }
    settings_.setValue("hidden/executables", hidden_);
    settings_.sync();
    updatePolicy();
    status_->setText(tr("已对此应用隐藏 AI 划词；可在隐藏应用列表中逐个恢复。"));
    QToolTip::showText(QCursor::pos(), tr("已对此应用隐藏 AI 划词，可在更多设置中恢复。"), nullptr, {}, 2500);
}
bool Controller::eventFilter(QObject *object, QEvent *event)
{
    if (object == &window_ && event->type() == QEvent::Hide) {
        hideApiKey();
        skillsPrewarm_.stop();
        ++skillsPageRevision_;
        skillsPageSelected_ = false;
        skillsPagePainted_ = false;
        skillsPageReady_ = false;
        skillsPageTimer_.invalidate();
    }
    if (object == featureSettings_ && event->type() == QEvent::Paint && window_.isVisible()
        && skillsPageSelected_ && !skillsPagePainted_) {
        skillsPagePainted_ = true;
        Log::write(Log::Level::Debug, "settings.page.first_paint", { {"code", "SKILLS"},
            {"elapsed_ms", skillsPageTimer_.isValid() ? skillsPageTimer_.elapsed() : 0} });
        const auto revision = skillsPageRevision_;
        QTimer::singleShot(0, this, [this, revision] {
            if (revision != skillsPageRevision_ || !window_.isVisible() || !skillsPageSelected_ || skillsPageReady_) return;
            skillsPageReady_ = true;
            Log::write(Log::Level::Debug, "settings.page.ready", { {"code", "SKILLS"},
                {"elapsed_ms", skillsPageTimer_.isValid() ? skillsPageTimer_.elapsed() : 0} });
        });
    }
    const auto *widget = qobject_cast<QWidget *>(object);
    if (widget && widget->property("settingsToggleLabel").toBool() && event->type() == QEvent::MouseButtonRelease) {
        auto *label = qobject_cast<QLabel *>(object);
        auto *control = label ? qobject_cast<QCheckBox *>(label->buddy()) : nullptr;
        const auto *mouse = static_cast<QMouseEvent *>(event);
        if (control && control->isEnabled() && mouse->button() == Qt::LeftButton) {
            control->setFocus(Qt::MouseFocusReason);
            control->click();
            return true;
        }
    }
    if (widget && widget->isWindow() && (event->type() == QEvent::Show || event->type() == QEvent::Hide || event->type() == QEvent::WinIdChange))
        QTimer::singleShot(0, this, &Controller::syncInternalWindows);
    if (object == &window_ && event->type() == QEvent::Close) { resetSettingsDraft(); window_.hide(); event->ignore(); return true; }
    return QObject::eventFilter(object, event);
}
void Controller::addHiddenApplication(const QString &executable)
{
    const auto language = interfaceLanguage(settings_.value("ui/language", "system").toString());
    auto *item = new QListWidgetItem(applicationDisplayText(applicationDisplayName(executable, language), executable), hiddenList_);
    item->setData(Qt::UserRole, executable);
    item->setToolTip(item->text());
}
}
