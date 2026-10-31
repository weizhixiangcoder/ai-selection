#include "controller.h"
#include "domain/contracts.h"
#include "startup.h"
#include "appidentity.h"
#include "ui/applicationinit.h"
#include "ui/featuresettings.h"
#include "ui/selectionanchor.h"
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QClipboard>
#include <QCloseEvent>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QFileInfo>
#include <QFormLayout>
#include <QGuiApplication>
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
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSystemTrayIcon>
#include <QMenu>
#include <QUuid>
#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>

namespace Selection {
static QString newId() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }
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
Controller::Controller(bool diagnosticOnly, QObject *parent, const QString &selectionBackend, bool uosCompatibilityExperiment)
    : QObject(parent), settings_("internal.ai-selection", "ai-selection-dev"), diagnosticOnly_(diagnosticOnly), uosCompatibilityExperiment_(uosCompatibilityExperiment), selectionBackend_(selectionBackend)
{
    preferences_ = FeaturePreferences::load(settings_);
    window_.setWindowTitle(tr("AI 划词 · 设置"));
    window_.resize(680, 780);
    auto *central = new QWidget(&window_);
    auto *layout = new QVBoxLayout(central);
    auto *notice = new QLabel(tr("登录桌面后后台运行，默认云端 GPT；也可切换本地 Ollama。\n只有点击技能/发送问题时才发送选区和问题；追问会携带本次会话已完成的问答。云端请求可能产生 API 费用。\n当前仅支持 DDE/X11，不保存历史。Fcitx兼容写回需桥接插件，不保证原子替换；独立插入尚未实现。"));
    notice->setWordWrap(true);
    layout->addWidget(notice);
    auto *autostart = new QCheckBox(tr("登录桌面时自动启动，常驻后台"));
    autostart->setChecked(autostartEnabled());
    autostart->setEnabled(!diagnosticOnly_);
    layout->addWidget(autostart);
    connect(autostart, &QCheckBox::toggled, this, [this, autostart](bool checked) {
        if (!setAutostartEnabled(checked)) {
            const QSignalBlocker blocker(autostart);
            autostart->setChecked(!checked);
            status_->setText(tr("保存自启动设置失败"));
        }
    });
    enabled_ = new QCheckBox(tr("启用鼠标划词（锁屏时暂停，解锁后恢复）"));
    enabled_->setChecked(!diagnosticOnly_ && settings_.value("capture/enabled", true).toBool());
    enabled_->setEnabled(!diagnosticOnly_ && qEnvironmentVariable("XDG_SESSION_TYPE") == "x11");
    layout->addWidget(enabled_);
    fcitxWriteback_ = new QCheckBox(tr("启用Fcitx5兼容写回（需插件，提交前确认）"));
    fcitxWriteback_->setObjectName("fcitxWritebackEnabled");
    fcitxWriteback_->setChecked(settings_.value("writeback/fcitxEnabled", true).toBool());
    fcitxWriteback_->setEnabled(!diagnosticOnly_);
    layout->addWidget(fcitxWriteback_);
    connect(fcitxWriteback_, &QCheckBox::toggled, this, [this](bool enabled) {
        settings_.setValue("writeback/fcitxEnabled", enabled);
        settings_.sync();
        updatePolicy();
    });
    writeTimeout_.setSingleShot(true);
    connect(&writeTimeout_, &QTimer::timeout, this, [this] {
        if (writeTransaction_.isEmpty()) return;
        writeTransaction_.clear();
        fcitxAvailable_ = false;
        if (result_) result_->writebackFinished(tr("写回结果无法确认，请检查原应用；不会自动重试。"));
    });
    auto *form = new QFormLayout;
    auto *language = new QComboBox;
    language->setObjectName("interfaceLanguage");
    language->addItem(tr("跟随系统"), "system");
    language->addItem(QStringLiteral("简体中文"), "zh_CN");
    language->addItem(QStringLiteral("English"), "en_US");
    language->setCurrentIndex(qMax(0, language->findData(settings_.value("ui/language", "system"))));
    form->addRow(tr("界面语言（重启后生效）"), language);
    connect(language, &QComboBox::currentIndexChanged, this, [this, language] {
        settings_.setValue("ui/language", language->currentData());
        settings_.sync();
        status_->setText(settings_.status() == QSettings::NoError ? tr("语言已保存，退出并重新启动应用后生效。") : tr("保存界面语言失败。"));
    });
    mode_ = new QComboBox;
    mode_->addItem(tr("云端 GPT（默认）"), "cloud");
    mode_->addItem(tr("本地 Ollama（不外发）"), "local");
    mode_->setCurrentIndex(settings_.value("ai/mode", "cloud").toString() == "local" ? 1 : 0);
    form->addRow(tr("模型模式"), mode_);
    cloudEndpoint_ = new QLineEdit(settings_.value("cloud/endpoint", "https://api.openai.com/v1/responses").toString());
    cloudEndpoint_->setObjectName("cloudEndpoint");
    cloudEndpoint_->setPlaceholderText("https://api.openai.com/v1/responses");
    cloudEndpoint_->setToolTip(tr("填写完整 Responses 接口地址，不是网站首页、API Key 或 /chat/completions 地址。"));
    cloudModel_ = new QLineEdit(settings_.value("cloud/model", "gpt-5-mini").toString());
    cloudModel_->setObjectName("cloudModel");
    cloudModel_->setPlaceholderText("gpt-5-mini");
    keyInput_ = new QLineEdit;
    keyInput_->setObjectName("apiKeyInput");
    keyInput_->setEchoMode(QLineEdit::Normal);
    keyInput_->setPlaceholderText(tr("填写你自己的 API Key；不会使用当前 AI 对话的内部凭据"));
    form->addRow(tr("云端 Responses 地址"), cloudEndpoint_);
    form->addRow(tr("云端模型"), cloudModel_);
    form->addRow(QStringLiteral("API Key"), keyInput_);
    endpoint_ = new QLineEdit(settings_.value("local/endpoint", "http://127.0.0.1:11434/api/chat").toString());
    model_ = new QLineEdit(settings_.value("local/model").toString());
    endpoint_->setAccessibleName(tr("本地推理地址"));
    model_->setAccessibleName(tr("本地模型名称"));
    form->addRow(tr("本地 endpoint"), endpoint_);
    form->addRow(tr("已安装的模型"), model_);
    auto updateMode = [this, form] {
        const bool local = mode_->currentData().toString() == "local";
        form->setRowVisible(endpoint_, local);
        form->setRowVisible(model_, local);
        form->setRowVisible(cloudEndpoint_, !local);
        form->setRowVisible(cloudModel_, !local);
        form->setRowVisible(keyInput_, !local);
    };
    connect(mode_, &QComboBox::currentIndexChanged, this, updateMode);
    updateMode();
    layout->addLayout(form);
    auto *credentialNotice = new QLabel(tr("API Key 输入时明文显示，请注意屏幕隐私。以明文保存在 %1（仅当前用户可读写），不使用密钥环。请勿分享或提交该文件。").arg(credentials_.path()));
    credentialNotice->setWordWrap(true);
    layout->addWidget(credentialNotice);
    keyStatus_ = new QLabel(tr("正在读取 API Key 配置…"));
    keyStatus_->setWordWrap(true);
    layout->addWidget(keyStatus_);
    modelStatus_ = new QLabel;
    modelStatus_->setObjectName("modelStatus");
    modelStatus_->setWordWrap(true);
    layout->addWidget(modelStatus_);
    save_ = new QPushButton(tr("保存模型配置"));
    save_->setObjectName("saveModelConfig");
    save_->setEnabled(!diagnosticOnly_);
    connect(save_, &QPushButton::clicked, this, &Controller::save);
    layout->addWidget(save_);
    test_ = new QPushButton(tr("测试已保存的云端配置（发送固定测试文本，可能产生费用）"));
    test_->setObjectName("testSavedCloudConfig");
    test_->setEnabled(!diagnosticOnly_);
    layout->addWidget(test_);
    auto *clearKey = new QPushButton(tr("删除已保存的 API Key"));
    clearKey->setEnabled(!diagnosticOnly_);
    layout->addWidget(clearKey);
    connect(clearKey, &QPushButton::clicked, this, [this] {
        dismiss();
        connectionTest_.cancel();
        clearingKey_ = true;
        pendingKey_.clear();
        modelStatus_->setText(tr("正在删除 API Key 配置…"));
        credentials_.save({}, {});
    });
    connect(&credentials_, &Credentials::loaded, this, [this](const QString &key, bool success) {
        cloudKey_ = key;
        keyStatus_->setText(!success ? tr("API Key 配置读取失败（%1）；请重新填写并保存。").arg(credentials_.error())
            : key.isEmpty() ? tr("尚未配置 API Key；请填写后保存。") : tr("已读取 API Key 配置；输入框留空保持原 Key 不变。"));
        if (key.isEmpty() && settings_.value("ai/mode", "cloud").toString() == "cloud") showSettings();
    });
    connect(&credentials_, &Credentials::saved, this, [this](bool success) {
        save_->setEnabled(!diagnosticOnly_);
        if (!success) {
            pendingKey_.clear();
            clearingKey_ = false;
            keyStatus_->setText(tr("API Key 配置操作失败（%1）；检查配置目录写入权限，输入框已保留供重试。").arg(credentials_.error()));
            modelStatus_->setText(tr("保存失败，未启用新模型配置。"));
            return;
        }
        cloudKey_ = pendingKey_;
        pendingKey_.clear();
        keyInput_->clear();
        keyStatus_->setText(cloudKey_.isEmpty() ? tr("API Key 已删除。") : tr("API Key 已保存到配置文件（权限 600）。"));
        if (!clearingKey_) applySettings();
        else modelStatus_->setText(tr("已删除 API Key；云端暂不可用。"));
        clearingKey_ = false;
    });
    connect(test_, &QPushButton::clicked, this, [this] {
        Log::write(Log::Level::Info, "settings.test.start");
        if (diagnosticOnly_ || uosCompatibilityExperiment_) {
            modelStatus_->setText(tr("诊断模式禁止模型请求。"));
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
        modelStatus_->setText(tr("正在测试云端连接…"));
        connectionTest_.start(QUrl(settings_.value("cloud/endpoint", "https://api.openai.com/v1/responses").toString()),
            settings_.value("cloud/model", "gpt-5-mini").toString(), cloudKey_,
            {QJsonObject{{"role", "user"}, {"content", "Reply with OK."}}});
    });
    connect(&connectionTest_, &OpenAIProvider::completed, this, [this] {
        Log::write(Log::Level::Info, "settings.test.completed");
        modelStatus_->setText(tr("云端连接成功，可以开始划词。"));
    });
    connect(&connectionTest_, &OpenAIProvider::failed, this, [this](const QString &code) {
        Log::write(Log::Level::Error, "settings.test.failed", {{"code", code}});
        modelStatus_->setText(tr("云端测试失败（%1）；检查地址、模型、Key、余额及网络。不会显示服务原始正文。").arg(code));
    });
    if (!diagnosticOnly_) QTimer::singleShot(0, this, [this] {
        credentials_.load(QUrl(settings_.value("cloud/endpoint", "https://api.openai.com/v1/responses").toString()).toString());
    });
    layout->addWidget(new QLabel(tr("隐藏的来源应用（按可执行路径识别，可逐项恢复）")));
    hiddenList_ = new QListWidget;
    hidden_ = settings_.value("hidden/executables").toStringList();
    hiddenList_->setObjectName("hiddenApplications");
    for (const auto &executable : hidden_) addHiddenApplication(executable);
    layout->addWidget(hiddenList_);
    auto *restore = new QPushButton(tr("恢复所选应用"));
    connect(restore, &QPushButton::clicked, this, [this] {
        auto *item = hiddenList_->currentItem();
        if (!item) return;
        hidden_.removeAll(item->data(Qt::UserRole).toString());
        delete item;
        settings_.setValue("hidden/executables", hidden_);
        settings_.sync();
        updatePolicy();
    });
    layout->addWidget(restore);
    auto *features = new FeatureSettings(preferences_, central);
    features->setEnabled(!diagnosticOnly_);
    layout->addWidget(features);
    connect(features, &FeatureSettings::saveRequested, this, [this, features] {
        const auto next = features->preferences();
        const auto error = next.validate();
        if (!error.isEmpty()) {
            status_->setText(tr("未保存划词设置（%1）：默认菜单须恰好 4 项且不重复；模板须为 1–4000 字符。").arg(error));
            features->showFeedback(status_->text());
            return;
        }
        dismiss();
        if (!next.save(settings_)) { status_->setText(tr("保存划词功能设置失败。")); features->showFeedback(status_->text()); return; }
        preferences_ = next;
        updatePolicy();
        status_->setText(tr("划词功能设置已保存，下次划词生效。"));
        features->showFeedback(status_->text());
    });
    auto *logLevel = new QComboBox(central);
    logLevel->setObjectName("diagnosticLogLevel");
    for (const auto &level : {QStringLiteral("off"), QStringLiteral("error"), QStringLiteral("info"), QStringLiteral("debug")})
        logLevel->addItem(level, level);
    logLevel->setCurrentIndex(logLevel->findData(Log::levelName(Log::level())));
    layout->addWidget(new QLabel(tr("诊断日志等级（仅本次运行，不保存正文或凭据）"), central));
    layout->addWidget(logLevel);
    connect(logLevel, &QComboBox::currentIndexChanged, this, [this, logLevel] {
        Log::Level level;
        if (Log::parseLevel(logLevel->currentData().toString(), level)) setLogLevel(level);
    });
    status_ = new QLabel(tr("正在启动私有选区代理…"));
    status_->setWordWrap(true);
    layout->addWidget(status_);
    auto *recover = new QPushButton(tr("恢复当前结果"));
    recover->setObjectName("restoreResult");
    connect(recover, &QPushButton::clicked, this, &Controller::restoreResult);
    layout->addWidget(recover);
    auto *quit = new QPushButton(tr("退出应用"));
    connect(quit, &QPushButton::clicked, qApp, &QApplication::quit);
    layout->addWidget(quit);
    auto *scroll = new QScrollArea(&window_);
    scroll->setWidgetResizable(true);
    scroll->setWidget(central);
    window_.setCentralWidget(scroll);
    qApp->installEventFilter(this);
    connect(enabled_, &QCheckBox::toggled, this, [this](bool enabled) {
        if (!diagnosticOnly_) { settings_.setValue("capture/enabled", enabled); settings_.sync(); }
        updatePolicy();
    });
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
        if (result_) result_->fail(tr("云端请求失败（%1）；检查 Key、模型、余额及网络。部分结果不可复制。").arg(code), true);
    });
    if (QSystemTrayIcon::isSystemTrayAvailable()) {
        auto *tray = new QSystemTrayIcon(QIcon::fromTheme("preferences-system"), this);
        auto *trayMenu = new QMenu(&window_);
        trayMenu->addAction(tr("设置"), this, &Controller::showSettings);
        trayMenu->addAction(tr("恢复当前结果"), this, &Controller::restoreResult);
        trayMenu->addAction(tr("关闭划词"), this, [this] { enabled_->setChecked(false); });
        trayMenu->addAction(tr("退出"), qApp, &QApplication::quit);
        tray->setContextMenu(trayMenu);
        tray->setToolTip(tr("AI 划词 · 开发基线"));
        connect(tray, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) { if (reason == QSystemTrayIcon::Trigger) showSettings(); });
        tray->show();
    }
    handshake_.setSingleShot(true);
    recovery_.setInterval(3000);
    connect(&recovery_, &QTimer::timeout, this, [this] {
        if (enabled_->isChecked() && !generation_.isEmpty()) updatePolicy();
    });
    connect(&handshake_, &QTimer::timeout, this, [this] { Log::write(Log::Level::Error, "agent.handshake.failed", {{"code", "HANDSHAKE_TIMEOUT"}}); dismiss(); enabled_->setChecked(false); agent_.kill(); status_->setText(tr("代理握手超时，划词已关闭")); });
    connect(&agent_, &QProcess::finished, this, [this](int exitCode, QProcess::ExitStatus exitStatus) {
        Log::write(stopping_ ? Log::Level::Info : Log::Level::Error, "agent.exited", {{"exit_code", exitCode}, {"exit_status", int(exitStatus)}});
        if (stopping_) return;
        handshake_.stop();
        dismiss();
        generation_.clear();
        enabled_->setChecked(false);
        status_->setText(tr("选区代理已停止；重新启动应用后恢复。"));
    });
#ifdef SELECTION_TESTING
    if (!qEnvironmentVariableIsSet("AI_SELECTION_SYNTHETIC_SESSION")) startAgent();
#else
    startAgent();
#endif
}
Controller::~Controller()
{
    stopping_ = true;
    dismiss();
    if (channel_ && !generation_.isEmpty()) channel_->send(envelope("Shutdown", generation_));
    if (!agent_.waitForFinished(1500)) { agent_.kill(); agent_.waitForFinished(1500); }
}
void Controller::showSettings() { Log::write(Log::Level::Debug, "settings.open"); window_.show(); window_.raise(); window_.activateWindow(); }
void Controller::restoreResult()
{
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
void Controller::startAgent()
{
    Log::write(Log::Level::Info, "agent.launch");
    int descriptors[2];
    if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, descriptors) != 0) { Log::write(Log::Level::Error, "agent.launch.failed", {{"code", "IPC_SOCKETPAIR_FAILED"}}); status_->setText("IPC_SOCKETPAIR_FAILED"); return; }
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
    connect(&agent_, &QProcess::started, this, [this, childDescriptor] {
        Log::write(Log::Level::Info, "agent.started");
        close(childDescriptor);
        channel_->send(envelope("Hello", {}));
    });
    connect(&agent_, &QProcess::errorOccurred, this, [this, childDescriptor](QProcess::ProcessError error) {
        Log::write(Log::Level::Error, "agent.process.failed", {{"code", "AGENT_PROCESS_ERROR"}, {"exit_status", int(error)}});
        if (error == QProcess::FailedToStart) { close(childDescriptor); handshake_.stop(); status_->setText("AGENT_START_FAILED"); }
    });
    channel_ = new Channel(parentDescriptor, this);
    connect(channel_, &Channel::messageReceived, this, &Controller::message);
    connect(channel_, &Channel::failed, this, [this](const QString &code) {
        if (stopping_) return;
        dismiss();
        status_->setText(code);
        enabled_->setChecked(false);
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
        status_->setText(tr("私有 IPC 已连接。请手动启用划词；不自动读取现有选区。"));
        updatePolicy();
        syncInternalWindows();
        return;
    }
    if (message.value("agent_generation").toString() != generation_) return;
    if (type == "Candidate") {
        Log::write(Log::Level::Debug, "selection.candidate");
        if (payload.value("session_generation").toString() == session_) {
            fcitxAvailable_ = false;
            if (result_) result_->setWritebackAvailable(false);
            if (!result_) dismiss(false);
            pendingCandidate_ = payload.value("candidate_id").toString();
            pendingCaptureRoute_ = payload.value("capture_route").toString();
        }
    } else if (type == "SelectionReady") {
        if (!enabled_->isChecked() || payload.value("session_generation").toString() != session_
            || pendingCandidate_.isEmpty() || payload.value("candidate_id").toString() != pendingCandidate_
            || hidden_.contains(payload.value("executable").toString()) || !validSelection(payload.value("text").toString())) {
            Log::write(Log::Level::Debug, "selection.ready.ignored", {{"code", "SELECTION_POLICY_REJECTED"}}); return;
        }
        anchor(payload);
        Log::write(Log::Level::Debug, "selection.ready");
    } else if (type == "FcitxCapability") {
        if (payload.value("session_generation").toString() == session_
            && payload.value("selection_id") == snapshot_.value("selection_id")) {
            fcitxAvailable_ = !uosCompatibilityExperiment_ && !snapshot_.value("read_only").toBool()
                && payload.value("available").toBool() && fcitxWriteback_->isChecked();
            if (result_) result_->setWritebackAvailable(fcitxAvailable_ && (effectiveSelection_.isEmpty()
                || effectiveSelection_ == snapshot_.value("text").toString()));
        }
    } else if (type == "FcitxOutcome") {
        if (!writeTransaction_.isEmpty() && payload.value("transaction_id").toString() == writeTransaction_) {
            writeTimeout_.stop();
            writeTransaction_.clear();
            fcitxAvailable_ = false;
            const auto code = payload.value("code").toString();
            Log::write(Log::Level::Info, "writeback.result", {{"code", code}});
            if (result_) result_->writebackFinished(code == "COMMIT_SENT"
                ? tr("已通过Fcitx提交，请检查原输入框；应用可能替换选区或插入，不代表编辑成功确认。")
                : code == "OUTCOME_UNKNOWN" ? tr("写回结果无法确认，请检查原应用；不会自动重试。")
                : tr("未提交写回（%1），请重新划词或复制结果。").arg(code));
        }
    } else if (type == "SelectionRejected") {
        if (payload.value("session_generation").toString() == session_ && payload.value("candidate_id").toString() == pendingCandidate_) {
            Log::write(Log::Level::Debug, "selection.rejected", {{"code", payload.value("error")}});
            pendingCandidate_.clear();
            pendingCaptureRoute_.clear();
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
        if (enabled_->isChecked() && !payload.value("enabled").toBool()) {
            if (payload.value("lock_known").toBool() && !payload.value("locked").toBool(true)) recovery_.start();
            status_->setText(tr("当前会话未满足安全取词条件，划词暂停。"));
        } else {
            recovery_.stop();
            status_->setText(enabled_->isChecked() ? tr("划词已启用；请用鼠标重新选中文字。") : tr("划词已暂停；可随时勾选启用。"));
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
            fcitxAvailable_ = false;
            if (result_) result_->setWritebackAvailable(false);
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
    dismiss();
    session_ = newId();
    if (channel_ && !generation_.isEmpty()) channel_->send(envelope("PolicyUpdate", generation_, {
        {"enabled", enabled_->isChecked()}, {"primary_compatibility", preferences_.primaryCompatibility},
        {"fcitx_writeback", !uosCompatibilityExperiment_ && fcitxWriteback_->isChecked()},
        {"hidden_executables", QJsonArray::fromStringList(hidden_)}, {"session_generation", session_}}));
}
void Controller::dismiss(bool cancelCapture)
{
    if (channel_ && !generation_.isEmpty() && !snapshot_.isEmpty())
        channel_->send(envelope("CancelFcitx", generation_, {{"session_generation", session_},
            {"selection_id", snapshot_.value("selection_id")}}));
    writeTimeout_.stop();
    writeTransaction_.clear();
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
    connect(panel, &ResultPanel::settingsRequested, this, &Controller::showSettings);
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
        if (!preferences_.primaryCompatibilityAcknowledged) {
            const QPointer<ResultPanel> panel = result_;
            const auto selectionId = snapshot_.value("selection_id");
            const auto session = session_;
            const auto answer = QMessageBox::question(result_, tr("首次使用兼容取词"),
                tr("兼容取词无法核实来源控件是否敏感，请勿处理密码或敏感信息。点击“是”将记住你的同意，今后点击AI功能会直接将选中文字发送给当前配置的本地或云端模型，不再逐次弹窗。可在划词功能设置中撤回同意或关闭兼容取词。是否同意？"),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
            if (!panel || result_ != panel || snapshot_.value("selection_id") != selectionId || session_ != session) return;
            if (answer != QMessageBox::Yes) { result_->fail(tr("未发送请求；请检查选区或关闭兼容取词。"), true); return; }
            settings_.setValue("capture/primaryCompatibilityAcknowledged", true);
            settings_.sync();
            if (settings_.status() != QSettings::NoError) {
                settings_.setValue("capture/primaryCompatibilityAcknowledged", false);
                result_->fail(tr("无法保存兼容取词确认，请检查配置文件权限后重试。"), true);
                return;
            }
            preferences_.primaryCompatibilityAcknowledged = true;
            if (auto *features = window_.findChild<FeatureSettings *>()) features->setCompatibilityAcknowledged(true);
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
    const bool cloudMode = settings_.value("ai/mode", "cloud").toString() != "local";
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
    if (cloudMode) cloud_.start(QUrl(settings_.value("cloud/endpoint", "https://api.openai.com/v1/responses").toString()),
        settings_.value("cloud/model", "gpt-5-mini").toString(), cloudKey_, conversation_.messages());
    else provider_.start(QUrl(settings_.value("local/endpoint", "http://127.0.0.1:11434/api/chat").toString()), settings_.value("local/model").toString(), conversation_.messages());
}
void Controller::writeback(const QString &text)
{
    if (!result_ || diagnosticOnly_ || uosCompatibilityExperiment_ || snapshot_.value("read_only").toBool()
        || !fcitxAvailable_ || !fcitxWriteback_->isChecked()
        || !writeTransaction_.isEmpty() || conversation_.active() || !channel_ || generation_.isEmpty()
        || text.isEmpty() || text.toUtf8().size() > MaximumOutputBytes
        || effectiveSelection_ != snapshot_.value("text").toString()) return;
    const QPointer<ResultPanel> panel = result_;
    const auto selection = snapshot_.value("selection_id");
    const auto session = session_;
    const auto answer = QMessageBox::question(panel, tr("确认Fcitx兼容写回"),
        tr("将向捕获时的原输入框提交当前完整回答。若原选区仍有效，应用通常会替换选区；否则可能插入文本。\n此方式没有宿主原子事务或编辑成功确认，不提供独立插入。请确认原文位置，提交后检查结果；不会自动重试。是否继续？"),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes || !panel || panel != result_ || !fcitxAvailable_
        || session != session_ || snapshot_.value("selection_id") != selection || !writeTransaction_.isEmpty()) return;
    writeTransaction_ = newId();
    panel->setWritebackPending(true);
    if (!channel_->send(envelope("FcitxCommit", generation_, {{"transaction_id", writeTransaction_},
        {"session_generation", session_}, {"selection_id", selection}, {"text", text}}))) {
        writeTransaction_.clear();
        fcitxAvailable_ = false;
        panel->writebackFinished(tr("写回结果无法确认，请检查原应用；不会自动重试。"));
        return;
    }
    writeTimeout_.start(4000);
}
void Controller::save()
{
    Log::write(Log::Level::Info, "settings.save.start", {{"mode", mode_->currentData().toString()}});
    if (diagnosticOnly_) { modelStatus_->setText(tr("诊断模式不能保存模型配置。")); return; }
    modelStatus_->setText(tr("正在保存模型配置…"));
    if (mode_->currentData().toString() == "local" && !validLoopbackEndpoint(QUrl(endpoint_->text()))) {
        Log::write(Log::Level::Error, "settings.save.rejected", {{"code", "LOCAL_ENDPOINT_INVALID"}});
        modelStatus_->setText(tr("本地模式仅接受 http://127.0.0.1:端口/api/chat 或 [::1]；配置未保存。"));
        return;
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
            return;
        }
        if (cloudModel_->text().trimmed().isEmpty()) {
            Log::write(Log::Level::Error, "settings.save.rejected", {{"code", "MODEL_EMPTY"}});
            modelStatus_->setText(tr("未保存（MODEL_EMPTY）：云端模型名不能为空，请填写服务支持的模型名，例如 gpt-5-mini。"));
            cloudModel_->setFocus();
            return;
        }
    }
    const auto previous = QUrl(settings_.value("cloud/endpoint", "https://api.openai.com/v1/responses").toString());
    const auto next = QUrl(cloudEndpoint_->text().trimmed());
    if (previous != next && !cloudKey_.isEmpty() && keyInput_->text().isEmpty()) {
        Log::write(Log::Level::Error, "settings.save.rejected", {{"code", "ENDPOINT_KEY_REQUIRED"}});
        modelStatus_->setText(tr("云端地址已改变，请重新填写该服务的 Key，避免把旧凭据发给其他服务。")); return;
    }
    if (keyInput_->text().contains('\n') || keyInput_->text().contains('\r')) {
        Log::write(Log::Level::Error, "settings.save.rejected", {{"code", "KEY_INVALID"}});
        modelStatus_->setText(tr("API Key 不能包含换行。")); return;
    }
    pendingConfiguration_ = {{"ai/mode", mode_->currentData().toString()}, {"cloud/endpoint", next.toString()},
        {"cloud/model", cloudModel_->text().trimmed()}, {"local/endpoint", endpoint_->text()}, {"local/model", model_->text().trimmed()}};
    dismiss();
    connectionTest_.cancel();
    if (!keyInput_->text().trimmed().isEmpty()) {
        pendingKey_ = keyInput_->text().trimmed();
        clearingKey_ = false;
        save_->setEnabled(false);
        credentials_.save(pendingKey_, next.toString());
    } else applySettings();
}
void Controller::applySettings()
{
    for (auto entry = pendingConfiguration_.begin(); entry != pendingConfiguration_.end(); ++entry)
        settings_.setValue(entry.key(), entry.value().toString());
    settings_.sync();
    dismiss();
    Log::write(settings_.status() == QSettings::NoError ? Log::Level::Info : Log::Level::Error,
        "settings.save.result", {{"success", settings_.status() == QSettings::NoError},
        {"code", settings_.status() == QSettings::NoError ? "OK" : "SETTINGS_WRITE_FAILED"}});
    modelStatus_->setText(settings_.status() == QSettings::NoError
        ? mode_->currentData().toString() == "cloud" && cloudKey_.isEmpty() ? tr("配置已保存，但尚缺 API Key，云端暂不可用。")
            : tr("模型配置已保存，可以开始划词。") : tr("配置保存失败"));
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
    const auto *widget = qobject_cast<QWidget *>(object);
    if (widget && widget->isWindow() && (event->type() == QEvent::Show || event->type() == QEvent::Hide || event->type() == QEvent::WinIdChange))
        QTimer::singleShot(0, this, &Controller::syncInternalWindows);
    if (object == &window_ && event->type() == QEvent::Close) { window_.hide(); event->ignore(); return true; }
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
