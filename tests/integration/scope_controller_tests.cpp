#include "app/controller.h"
#include "app/modeldefaults.h"
#include "ui/applicationinit.h"
#include "ui/featuresettings.h"
#include <DApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusVirtualObject>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMouseEvent>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QToolButton>
#include <QTranslator>
#include <QWindow>
#include <QScopeGuard>
#include <QTemporaryFile>
#include <QTemporaryDir>
#include <QTcpServer>
#include <QTcpSocket>
#include <QtTest>
#include <memory>
#include <sys/socket.h>
#include <unistd.h>
#include <cstdio>
#include <xcb/xcb.h>

namespace Selection {
class StalledKeyring : public QDBusVirtualObject {
public:
    QString introspect(const QString &) const override { return {}; }
    bool handleMessage(const QDBusMessage &message, const QDBusConnection &connection) override
    {
        message.setDelayedReply(true);
        std::puts("synthetic-keyring-request");
        std::fflush(stdout);
        QTimer::singleShot(2500, this, [message, connection] {
            connection.send(message.createErrorReply("org.freedesktop.DBus.Error.Failed", "Synthetic keyring unavailable"));
        });
        return true;
    }
};
class ScopeTests : public QObject {
    Q_OBJECT
private:
    QTcpServer server_;
    QList<QJsonObject> requests_;
    QPointer<QTcpSocket> pending_;
    bool automatic_ = true;
    void respond(const QString &answer, bool complete = true)
    {
        QVERIFY(pending_);
        const auto body = QJsonDocument(QJsonObject{{"message", QJsonObject{{"role", "assistant"}, {"content", answer}}},
            {"done", complete}, {"done_reason", "stop"}}).toJson(QJsonDocument::Compact) + "\n";
        pending_->write("HTTP/1.1 200 OK\r\nContent-Type: application/x-ndjson\r\nContent-Length: "
            + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body);
        pending_->disconnectFromHost();
        pending_ = nullptr;
    }
    static QJsonObject snapshot(const QString &text = QStringLiteral("Synthetic selected material"))
    {
        return {{"text", text}, {"privacy", "Normal"}, {"executable", "/synthetic/scope-editor"}, {"write_capability", "unsupported"}};
    }
    static QJsonObject wpsSnapshot()
    {
        auto selection = snapshot();
        selection.insert("selection_id", "synthetic-wps-selection");
        selection.insert("capture_method", "primary-compat");
        selection.insert("capture_route", "wps-writer-primary");
        selection.insert("privacy_verified", false);
        selection.insert("read_only", true);
        return selection;
    }
    static void configure(quint16 port)
    {
        QSettings settings("internal.ai-selection", "ai-selection-dev");
        settings.clear();
        settings.setValue("capture/enabled", false);
        settings.setValue("ai/mode", "local");
        settings.setValue("local/model", "synthetic-model");
        settings.setValue("local/endpoint", QString("http://127.0.0.1:%1/api/chat").arg(port));
        settings.sync();
    }
    static QPushButton *button(QWidget *widget, const QString &label)
    {
        for (auto *candidate : widget->findChildren<QPushButton *>())
            if (candidate->text() == label) return candidate;
        return nullptr;
    }
private slots:
    void unknownLockStateDoesNotPauseCurrentScope()
    {
        Controller controller(true);
        controller.generation_ = "synthetic-agent";
        controller.session_ = "synthetic-session";
        controller.anchor(snapshot());
        QVERIFY(controller.anchor_);
        controller.status_->setText("synthetic-ready");
        controller.message(envelope("LockState", controller.generation_, {{"known", false}, {"locked", true}}));
        QVERIFY(controller.anchor_);
        QVERIFY(!controller.snapshot_.isEmpty());
        QCOMPARE(controller.status_->text(), QStringLiteral("synthetic-ready"));
    }
    void desktopDisconnectStillCancelsActiveWork()
    {
        Controller controller(true);
        controller.generation_ = "synthetic-agent";
        controller.session_ = "synthetic-session";
        controller.anchor(snapshot());
        controller.pendingCandidate_ = "synthetic-candidate";
        controller.pendingCaptureRoute_ = "wps-writer-primary";
        controller.writeTransaction_ = "synthetic-transaction";
        controller.pendingWriteText_ = "synthetic-draft";
        controller.writeDispatch_.start(1000);
        controller.writeTimeout_.start(1000);
        controller.recovery_.start();
        controller.message(envelope("SessionUnavailable", controller.generation_, {{"session_generation", "stale-session"}}));
        QVERIFY(controller.anchor_);
        QVERIFY(!controller.writeTransaction_.isEmpty());
        controller.message(envelope("SessionUnavailable", controller.generation_, {{"session_generation", controller.session_}}));
        QVERIFY(!controller.anchor_ && !controller.result_ && controller.snapshot_.isEmpty());
        QVERIFY(controller.pendingCandidate_.isEmpty() && controller.pendingCaptureRoute_.isEmpty());
        QVERIFY(controller.writeTransaction_.isEmpty() && controller.pendingWriteText_.isEmpty());
        QVERIFY(!controller.writeDispatch_.isActive() && !controller.writeTimeout_.isActive());
        QVERIFY(!controller.recovery_.isActive());
        QVERIFY(controller.status_->text().contains(QStringLiteral("桌面连接不可用")));
    }
    void desktopDisconnectPreservesWriteWarning_data()
    {
        QTest::addColumn<bool>("outcomeReceived");
        QTest::newRow("commit-in-flight") << false;
        QTest::newRow("unknown-already-received") << true;
    }
    void desktopDisconnectPreservesWriteWarning()
    {
        QFETCH(bool, outcomeReceived);
        Controller controller(true);
        controller.generation_ = "synthetic-agent";
        controller.session_ = "synthetic-session";
        controller.anchor(snapshot());
        controller.writeTransaction_ = "synthetic-transaction";
        controller.writeDispatched_ = true;
        if (outcomeReceived) controller.message(envelope("FcitxOutcome", controller.generation_,
            {{"transaction_id", controller.writeTransaction_}, {"code", "OUTCOME_UNKNOWN"}}));
        controller.message(envelope("SessionUnavailable", controller.generation_, {{"session_generation", controller.session_}}));
        QVERIFY(controller.writeTransaction_.isEmpty());
        QVERIFY(!controller.result_ && !controller.anchor_);
        QVERIFY(controller.status_->text().contains(QStringLiteral("检查原应用")));
        QVERIFY(controller.status_->text().contains(QStringLiteral("不要重复提交")));
        controller.message(envelope("Capabilities", controller.generation_, {{"error", "X11_DISCONNECTED"}}));
        QVERIFY(controller.status_->text().contains(QStringLiteral("检查原应用")));
        QVERIFY(controller.status_->text().contains(QStringLiteral("不要重复提交")));
    }
    void unavailableDesktopDoesNotRetryPolicy()
    {
        Controller controller(true);
        controller.generation_ = "synthetic-agent";
        controller.session_ = "synthetic-session";
        controller.captureEnabled_ = true;
        controller.recovery_.start();
        controller.message(envelope("PolicyAck", controller.generation_,
            {{"session_generation", controller.session_}, {"enabled", false}, {"x11_available", false}}));
        QVERIFY(!controller.recovery_.isActive());
        QVERIFY(!controller.enabled_->text().contains(QStringLiteral("锁屏")));
    }
    void apiKeyVisibility_data()
    {
        QTest::addColumn<bool>("english");
        QTest::newRow("Chinese") << false;
        QTest::newRow("English") << true;
    }
    void apiKeyVisibility()
    {
        QFETCH(bool, english);
        QTranslator translator;
        if (english) {
            QVERIFY(translator.load(QStringLiteral(":/i18n/ai-selection_en_US.qm")));
            QVERIFY(qApp->installTranslator(&translator));
        }
        const auto cleanup = qScopeGuard([&] { qApp->removeTranslator(&translator); });
        Controller controller(false);
        QTRY_VERIFY(!controller.credentialsPending_);
        controller.cloudKey_ = "synthetic-saved-key";
        controller.mode_->setCurrentIndex(0);
        controller.showSettings(Controller::SettingsPage::Model);
        auto *toggle = controller.window_.findChild<QPushButton *>("toggleApiKeyVisibility");
        QVERIFY(toggle);
        QVERIFY(toggle->isVisible());
        QVERIFY(toggle->isEnabled());
        QCOMPARE(controller.keyInput_->echoMode(), QLineEdit::Password);
        QVERIFY(controller.keyInput_->text().isEmpty());
        QCOMPARE(toggle->text(), english ? QStringLiteral("Show") : QStringLiteral("显示"));
        toggle->click();
        QCOMPARE(controller.keyInput_->echoMode(), QLineEdit::Normal);
        QVERIFY(controller.keyInput_->text() == QStringLiteral("synthetic-saved-key"));
        QCOMPARE(toggle->text(), english ? QStringLiteral("Hide") : QStringLiteral("隐藏"));
        toggle->click();
        QCOMPARE(controller.keyInput_->echoMode(), QLineEdit::Password);
        QVERIFY(controller.keyInput_->text().isEmpty());
        controller.keyInput_->setText("synthetic-draft");
        toggle->click();
        QCOMPARE(controller.keyInput_->echoMode(), QLineEdit::Normal);
        QVERIFY(controller.keyInput_->text() == QStringLiteral("synthetic-draft"));
        toggle->click();
        QVERIFY(controller.keyInput_->text() == QStringLiteral("synthetic-draft"));
        controller.keyInput_->clear();
        toggle->click();
        controller.keyInput_->setFocus();
        QTest::keyClick(controller.keyInput_, Qt::Key_End);
        QTest::keyClicks(controller.keyInput_, "-edited");
        toggle->click();
        QCOMPARE(controller.keyInput_->echoMode(), QLineEdit::Password);
        QVERIFY(controller.keyInput_->text() == QStringLiteral("synthetic-saved-key-edited"));
        QVERIFY(controller.cloudKey_ == QStringLiteral("synthetic-saved-key"));
    }
    void apiKeyVisibilityResetsAtSettingsBoundaries()
    {
        Controller controller(false);
        QTRY_VERIFY(!controller.credentialsPending_);
        controller.mode_->setCurrentIndex(0);
        controller.cloudKey_ = "synthetic-saved-key";
        controller.showSettings(Controller::SettingsPage::Model);
        auto *toggle = controller.window_.findChild<QPushButton *>("toggleApiKeyVisibility");
        QVERIFY(toggle);
        toggle->click();
        controller.showSettings(Controller::SettingsPage::Overview);
        QCOMPARE(controller.keyInput_->echoMode(), QLineEdit::Password);
        QVERIFY(controller.keyInput_->text().isEmpty());
        controller.showSettings(Controller::SettingsPage::Model);
        toggle->click();
        controller.mode_->setCurrentIndex(1);
        QCOMPARE(controller.keyInput_->echoMode(), QLineEdit::Password);
        QVERIFY(controller.keyInput_->text().isEmpty());
        QVERIFY(!toggle->isVisible());
        controller.mode_->setCurrentIndex(0);
        QVERIFY(toggle->isVisible());
        toggle->click();
        controller.window_.hide();
        QCOMPARE(controller.keyInput_->echoMode(), QLineEdit::Password);
        QVERIFY(controller.keyInput_->text().isEmpty());
        controller.showSettings(Controller::SettingsPage::Model);
        toggle->click();
        controller.window_.close();
        QCOMPARE(controller.keyInput_->echoMode(), QLineEdit::Password);
        QVERIFY(controller.keyInput_->text().isEmpty());
        controller.showSettings(Controller::SettingsPage::Model);
        toggle->click();
        controller.resetSettingsDraft();
        QCOMPARE(controller.keyInput_->echoMode(), QLineEdit::Password);
        QVERIFY(controller.keyInput_->text().isEmpty());
        controller.keyInput_->setText("synthetic-draft");
        toggle->click();
        controller.showSettings(Controller::SettingsPage::Overview);
        QCOMPARE(controller.keyInput_->echoMode(), QLineEdit::Password);
        QVERIFY(controller.keyInput_->text() == QStringLiteral("synthetic-draft"));
    }
    void savedKeyPreviewIsNotANewCredential()
    {
        Controller controller(false);
        QTRY_VERIFY(!controller.credentialsPending_);
        controller.mode_->setCurrentIndex(0);
        controller.cloudKey_ = "synthetic-bundled-key";
        auto *toggle = controller.window_.findChild<QPushButton *>("toggleApiKeyVisibility");
        QVERIFY(toggle);
        QSignalSpy saved(&controller.credentials_, &Credentials::saved);
        const auto originalEndpoint = controller.settings_.value("cloud/endpoint", DefaultCloudEndpoint).toString();
        toggle->click();
        QVERIFY(controller.keyInput_->text() == controller.cloudKey_);
        QVERIFY(controller.save());
        QCOMPARE(saved.size(), 0);
        QVERIFY(controller.keyInput_->text().isEmpty());
        QCOMPARE(controller.keyInput_->echoMode(), QLineEdit::Password);
        toggle->click();
        controller.cloudEndpoint_->setText("https://changed.invalid/v1/responses");
        QVERIFY(!controller.save());
        QVERIFY(controller.modelStatus_->text().contains(QStringLiteral("云端地址已改变")));
        QCOMPARE(controller.settings_.value("cloud/endpoint").toString(), originalEndpoint);
        QCOMPARE(saved.size(), 0);
        QVERIFY(controller.cloudKey_ == QStringLiteral("synthetic-bundled-key"));
    }
    void savedKeyPreviewDoesNotBlockSavedCloudTest()
    {
        Controller controller(false);
        QTRY_VERIFY(!controller.credentialsPending_);
        controller.cloudKey_ = "synthetic-saved-key";
        controller.settings_.setValue("cloud/endpoint", "http://invalid.test/not-responses");
        auto *toggle = controller.window_.findChild<QPushButton *>("toggleApiKeyVisibility");
        QVERIFY(toggle);
        QSignalSpy failed(&controller.connectionTest_, &OpenAIProvider::failed);
        toggle->click();
        controller.test_->click();
        QCOMPARE(failed.size(), 1);
        QCOMPARE(failed.first().first().toString(), QStringLiteral("CONFIG_INVALID"));
        QVERIFY(controller.keyInput_->text().isEmpty());
        QCOMPARE(controller.keyInput_->echoMode(), QLineEdit::Password);
        controller.keyInput_->setText("synthetic-unsaved-draft");
        toggle->click();
        controller.test_->click();
        QCOMPARE(failed.size(), 1);
        QVERIFY(controller.modelStatus_->text().contains(QStringLiteral("未保存的 Key")));
        QVERIFY(controller.keyInput_->text() == QStringLiteral("synthetic-unsaved-draft"));
        QCOMPARE(controller.keyInput_->echoMode(), QLineEdit::Password);
    }
    void apiKeyPreviewUnavailableInRestrictedOrPendingModes()
    {
        Controller diagnostic(true);
        Controller experiment(false, nullptr, "x11", true);
        Controller normal(false);
        QTRY_VERIFY(!normal.credentialsPending_);
        for (auto *controller : {&diagnostic, &experiment, &normal}) {
            controller->cloudKey_ = "synthetic-restricted-key";
            controller->credentialsPending_ = true;
            auto *toggle = controller->window_.findChild<QPushButton *>("toggleApiKeyVisibility");
            QVERIFY(toggle);
            toggle->click();
            QVERIFY(controller->keyInput_->text().isEmpty());
        }
        diagnostic.credentialsPending_ = false;
        experiment.credentialsPending_ = false;
        for (auto *controller : {&diagnostic, &experiment}) {
            controller->window_.findChild<QPushButton *>("toggleApiKeyVisibility")->click();
            QVERIFY(controller->keyInput_->text().isEmpty());
        }
    }
    void cloudTestCompletionRemasksApiKey_data()
    {
        QTest::addColumn<bool>("success");
        QTest::addColumn<bool>("edited");
        QTest::newRow("success-preview") << true << false;
        QTest::newRow("failure-preview") << false << false;
        QTest::newRow("success-edited") << true << true;
        QTest::newRow("failure-edited") << false << true;
    }
    void cloudTestCompletionRemasksApiKey()
    {
        QFETCH(bool, success);
        QFETCH(bool, edited);
        Controller controller(false);
        QTRY_VERIFY(!controller.credentialsPending_);
        controller.mode_->setCurrentIndex(0);
        controller.cloudKey_ = "synthetic-saved-key";
        controller.showSettings(Controller::SettingsPage::Model);
        emit controller.connectionTest_.phaseChanged("request_started", 0, 0, 1);
        auto *toggle = controller.window_.findChild<QPushButton *>("toggleApiKeyVisibility");
        QVERIFY(toggle);
        toggle->click();
        if (edited) {
            controller.keyInput_->setFocus();
            QTest::keyClick(controller.keyInput_, Qt::Key_End);
            QTest::keyClicks(controller.keyInput_, "-edited");
        }
        QCOMPARE(controller.keyInput_->echoMode(), QLineEdit::Normal);
        QTimer::singleShot(20, &controller, [&] {
            if (success) emit controller.connectionTest_.completed("synthetic-completion");
            else emit controller.connectionTest_.failed("CLOUD_UNAVAILABLE");
        });
        QTRY_VERIFY(controller.modelStatus_->text().contains(success
            ? QStringLiteral("云端连接成功") : QStringLiteral("云端测试失败")));
        QCOMPARE(controller.keyInput_->echoMode(), QLineEdit::Password);
        if (edited) QVERIFY(controller.keyInput_->text() == QStringLiteral("synthetic-saved-key-edited"));
        else QVERIFY(controller.keyInput_->text().isEmpty());
        QVERIFY(controller.cloudKey_ == QStringLiteral("synthetic-saved-key"));
    }
    void startupAgentHandshakeUsesJsonWithoutCallingSecretService()
    {
        auto *bus = QDBusConnection::sessionBus().interface();
        QVERIFY(bus);
        if (bus->isServiceRegistered("org.freedesktop.secrets").value())
            QSKIP("Requires a private session bus without an existing Secret Service");
        QProcess keyring;
        keyring.start(QCoreApplication::applicationFilePath(), {"--synthetic-stalled-keyring"});
        const auto stopKeyring = qScopeGuard([&] {
            keyring.kill();
            keyring.waitForFinished();
        });
        QVERIFY(keyring.waitForStarted());
        QTRY_VERIFY_WITH_TIMEOUT(bus->isServiceRegistered("org.freedesktop.secrets").value(), 2000);
        QTemporaryDir configuration;
        const auto previousConfiguration = qgetenv("XDG_CONFIG_HOME");
        qputenv("XDG_CONFIG_HOME", configuration.path().toUtf8());
        const auto restoreConfiguration = qScopeGuard([&] { qputenv("XDG_CONFIG_HOME", previousConfiguration); });
        QSettings settings("internal.ai-selection", "ai-selection-dev");
        settings.setValue("capture/enabled", false);
        settings.sync();
        Credentials savedCredentials;
        QSignalSpy saved(&savedCredentials, &Credentials::saved);
        savedCredentials.save("synthetic-startup-key", QString::fromLatin1(DefaultCloudEndpoint));
        QCOMPARE(saved.size(), 1);
        QVERIFY(saved.first().first().toBool());
        Controller controller(false);
        QSignalSpy loaded(&controller.credentials_, &Credentials::loaded);
        int timerTicks = 0;
        QTimer heartbeat;
        connect(&heartbeat, &QTimer::timeout, this, [&] { ++timerTicks; });
        heartbeat.start(10);
        controller.startAgent();
        QTRY_VERIFY_WITH_TIMEOUT(!controller.generation_.isEmpty(), 1000);
        QCOMPARE(controller.agent_.state(), QProcess::Running);
        QTRY_COMPARE_WITH_TIMEOUT(loaded.size(), 1, 1000);
        QVERIFY(loaded.first().at(1).toBool());
        QVERIFY(controller.cloudKey_ == QStringLiteral("synthetic-startup-key"));
        QTRY_VERIFY_WITH_TIMEOUT(timerTicks >= 3, 500);
        QCOMPARE(keyring.bytesAvailable(), qint64(0));
    }
    void emptyConfigurationUsesDefaultCloudEndpoint()
    {
        QSettings settings("internal.ai-selection", "ai-selection-dev");
        settings.clear();
        settings.sync();
        Controller controller(true);
        QCOMPARE(controller.mode_->currentData().toString(), QStringLiteral("cloud"));
        QCOMPARE(controller.cloudModel_->text(), QStringLiteral("gpt-6.1-sol-pool"));
        QCOMPARE(controller.cloudEndpoint_->text(), QStringLiteral("https://sectoken.cqcyht.com/v1/responses"));
    }
    void savedOldCloudConfigurationIsPreserved()
    {
        QSettings settings("internal.ai-selection", "ai-selection-dev");
        settings.setValue("ai/mode", "local");
        settings.setValue("cloud/endpoint", "https://sectoken.cn/v1/responses");
        settings.setValue("cloud/model", "previous-saved-model");
        settings.sync();
        Controller controller(true);
        QCOMPARE(controller.mode_->currentData().toString(), QStringLiteral("local"));
        QCOMPARE(controller.cloudEndpoint_->text(), QStringLiteral("https://sectoken.cn/v1/responses"));
        QCOMPARE(controller.cloudModel_->text(), QStringLiteral("previous-saved-model"));
    }
    void compatibilityEnabledDefaultsAcceptedWithoutPopup()
    {
        Controller controller(false);
        QVERIFY(controller.preferences_.primaryCompatibility);
        QVERIFY(controller.preferences_.primaryCompatibilityAcknowledged);
    }
    void missingCredentialNeverOpensSettingsAndUserKeyWins()
    {
        Controller controller(true);
        controller.settings_.setValue("ai/mode", "cloud");
        controller.diagnosticOnly_ = false;
        QVERIFY(!controller.window_.isVisible());
        emit controller.credentials_.loaded({}, false);
        QVERIFY(controller.cloudKey_.isEmpty());
        QVERIFY(!controller.window_.isVisible());
        emit controller.credentials_.loaded("synthetic-user-key", true);
        QCOMPARE(controller.cloudKey_, QString("synthetic-user-key"));
        QVERIFY(!controller.window_.isVisible());
        controller.settings_.setValue("cloud/bundledDisabled", true);
        emit controller.credentials_.loaded({}, true);
        QVERIFY(controller.cloudKey_.isEmpty());
    }
    void successfulCredentialDeletionDisablesBundledFallback()
    {
        Controller controller(true);
        controller.diagnosticOnly_ = false;
        controller.cloudKey_ = "synthetic-user-key";
        auto *remove = controller.window_.findChild<QPushButton *>("deleteSavedKey");
        QVERIFY(remove);
        remove->setEnabled(true);
        {
            const QSignalBlocker block(&controller.credentials_);
            remove->click();
        }
        QVERIFY(controller.settings_.value("cloud/bundledDisabled").toBool());
        emit controller.credentials_.saved(true);
        QVERIFY(controller.cloudKey_.isEmpty());
    }
    void failedCredentialDeletionStillDisablesBundledFallback()
    {
        Controller controller(true);
        controller.diagnosticOnly_ = false;
        controller.credentialsPending_ = true;
        controller.cloudKey_ = "synthetic-bundled-key";
        auto *remove = controller.window_.findChild<QPushButton *>("deleteSavedKey");
        QVERIFY(remove);
        remove->setEnabled(true);
        {
            const QSignalBlocker block(&controller.credentials_);
            remove->click();
        }
        emit controller.credentials_.saved(false);
        QVERIFY(controller.settings_.value("cloud/bundledDisabled").toBool());
        QVERIFY(controller.cloudKey_.isEmpty());
        QVERIFY(!controller.credentialsPending_);
        QVERIFY(controller.modelStatus_->text().contains(QStringLiteral("保存失败")));
    }
    void pendingCredentialReadBlocksCloudAndExperimentSkipsSecrets()
    {
        Controller controller(true);
        controller.diagnosticOnly_ = false;
        controller.credentialsPending_ = true;
        controller.settings_.setValue("ai/mode", "cloud");
        controller.cloudKey_ = "synthetic-key";
        controller.anchor(snapshot());
        controller.generate(QStringLiteral("翻译"));
        QVERIFY(controller.result_);
        QVERIFY(controller.result_->findChild<QLabel *>("resultStatus")->text().contains(QStringLiteral("正在读取")));
        Controller experiment(false, nullptr, "x11", true);
        QVERIFY(!experiment.credentialsPending_);
        emit experiment.credentials_.loaded("synthetic-secret", true);
        QVERIFY(experiment.cloudKey_.isEmpty());
    }
    void diagnosticAgentStartupAndRestartPreserveCapture_data()
    {
        QTest::addColumn<bool>("captureEnabled");
        QTest::addColumn<bool>("ipcFailure");
        QTest::addColumn<bool>("dispatched");
        QTest::newRow("enabled-process-exit") << true << false << false;
        QTest::newRow("disabled-process-exit") << false << false << false;
        QTest::newRow("enabled-ipc-failure") << true << true << false;
        QTest::newRow("dispatched-unknown-retained") << true << true << true;
    }
    void diagnosticAgentStartupAndRestartPreserveCapture()
    {
        QFETCH(bool, captureEnabled);
        QFETCH(bool, ipcFailure);
        QFETCH(bool, dispatched);
        Controller controller(true);
        controller.startAgent();
        QTRY_VERIFY_WITH_TIMEOUT(!controller.generation_.isEmpty(), 5000);
        QCOMPARE(controller.agent_.state(), QProcess::Running);
        QVERIFY(controller.agent_.arguments().contains("--diagnostic-only"));
        controller.captureEnabled_ = captureEnabled;
        controller.enabled_->setChecked(captureEnabled);
        controller.snapshot_ = snapshot();
        controller.session_ = "synthetic-agent-session";
        controller.fcitxAvailable_ = true;
        controller.result_ = new ResultPanel("解释", "synthetic-selected");
        controller.result_->finish("synthetic-retained-answer", "done");
        const auto result = controller.result_;
        controller.writeTransaction_ = "synthetic-unsent-transaction";
        controller.writeDispatched_ = dispatched;
        controller.pendingWriteText_ = "synthetic-never-commit";
        controller.pendingWriteSelection_ = "synthetic-selection";
        controller.pendingWriteSession_ = controller.session_;
        controller.writeDispatch_.start(200);
        const auto generation = controller.generation_;
        if (ipcFailure) emit controller.channel_->failed("SYNTHETIC_IPC_FAILURE");
        else controller.agent_.kill();
        QTRY_COMPARE(controller.agent_.state(), QProcess::NotRunning);
        QCOMPARE(controller.captureEnabled_, captureEnabled);
        QCOMPARE(controller.enabled_->isChecked(), captureEnabled);
        QVERIFY(controller.snapshot_.isEmpty());
        QVERIFY(controller.writeTransaction_.isEmpty());
        QVERIFY(controller.pendingWriteText_.isEmpty());
        QVERIFY(controller.pendingWriteSelection_.isEmpty());
        QVERIFY(controller.pendingWriteSession_.isEmpty());
        QVERIFY(!controller.writeDispatch_.isActive());
        QVERIFY(!controller.writeTimeout_.isActive());
        QVERIFY(!controller.fcitxAvailable_);
        QTRY_VERIFY_WITH_TIMEOUT(!controller.generation_.isEmpty() && controller.generation_ != generation, 5000);
        QCOMPARE(controller.agent_.state(), QProcess::Running);
        QCOMPARE(controller.captureEnabled_, captureEnabled);
        QVERIFY(controller.writeTransaction_.isEmpty());
        QVERIFY(!controller.writeDispatch_.isActive());
        QVERIFY(result);
        QCOMPARE(controller.result_, result);
        QVERIFY(controller.result_->findChild<QLabel *>("resultStatus")->text().contains(
            dispatched ? QStringLiteral("无法确认") : QStringLiteral("未提交")));
    }
    void diagnosticAgentRetriesAreBoundedAndExplicitActivationRecovers_data()
    {
        QTest::addColumn<bool>("successfulHandshakes");
        QTest::newRow("initial-agent-exits") << false;
        QTest::newRow("successful-handshakes-do-not-reset-budget") << true;
    }
    void diagnosticAgentRetriesAreBoundedAndExplicitActivationRecovers()
    {
        QFETCH(bool, successfulHandshakes);
        Controller controller(true, nullptr, successfulHandshakes ? "x11" : "synthetic-invalid-backend");
        controller.captureEnabled_ = true;
        controller.enabled_->setChecked(true);
        QSignalSpy launches(&controller.agent_, &QProcess::started);
        QList<qint64> launchTimes;
        QElapsedTimer elapsed;
        elapsed.start();
        connect(&controller.agent_, &QProcess::started, this, [&] { launchTimes.append(elapsed.elapsed()); });
        controller.startAgent();
        if (successfulHandshakes) {
            QString previousGeneration;
            for (int launch = 1; launch <= 4; ++launch) {
                QTRY_VERIFY_WITH_TIMEOUT(!controller.generation_.isEmpty() && controller.generation_ != previousGeneration, 5000);
                QCOMPARE(launches.size(), launch);
                previousGeneration = controller.generation_;
                controller.agent_.kill();
                QTRY_COMPARE(controller.agent_.state(), QProcess::NotRunning);
            }
        }
        QTRY_COMPARE_WITH_TIMEOUT(launches.size(), 4, 8000);
        QTRY_COMPARE(controller.agent_.state(), QProcess::NotRunning);
        QTest::qWait(1300);
        QCOMPARE(launches.size(), 4);
        QCOMPARE(launchTimes.size(), 4);
        for (int index = 1; index < launchTimes.size(); ++index)
            QVERIFY2(launchTimes.at(index) - launchTimes.at(index - 1) >= 900, "Agent restart must wait approximately one second");
        QVERIFY(elapsed.elapsed() < 30000);
        QVERIFY(controller.captureEnabled_);
        QVERIFY(controller.enabled_->isChecked());
        controller.selectionBackend_ = "x11";
        controller.ensureAgent();
        QTRY_VERIFY_WITH_TIMEOUT(!controller.generation_.isEmpty(), 5000);
        QCOMPARE(controller.agent_.state(), QProcess::Running);
        QCOMPARE(launches.size(), 5);
        const auto generation = controller.generation_;
        const auto process = controller.agent_.processId();
        controller.ensureAgent();
        QTest::qWait(1200);
        QCOMPARE(launches.size(), 5);
        QCOMPARE(controller.agent_.processId(), process);
        QCOMPARE(controller.generation_, generation);
        QVERIFY(controller.captureEnabled_);
    }
    void resultModelSettingsTargetsModelPage()
    {
        Controller controller(false);
        controller.snapshot_ = snapshot();
        controller.session_ = "synthetic-session";
        controller.generate("问 AI");
        QVERIFY(controller.result_);
        auto *settingsButton = button(controller.result_, QStringLiteral("模型设置"));
        QVERIFY(settingsButton);
        settingsButton->click();
        QVERIFY(controller.window_.isVisible());
        auto *navigation = controller.window_.findChild<QListWidget *>("settingsNavigation");
        QVERIFY(navigation);
        QCOMPARE(navigation->currentRow(), 3);
        QVERIFY(controller.result_);
        controller.showSettings();
        QCOMPARE(navigation->currentRow(), 0);
    }
    void cloudTestPhaseFeedback()
    {
        Controller controller(false);
        for (const auto &phase : {QString("validated"), QString("request_started"), QString("response_headers"), QString("streaming")}) {
            QVERIFY(QMetaObject::invokeMethod(&controller.connectionTest_, "phaseChanged", Qt::DirectConnection,
                Q_ARG(QString, phase), Q_ARG(int, 200), Q_ARG(int, 0), Q_ARG(qint64, 12)));
            QVERIFY2(controller.modelStatus_->text().contains(phase), qPrintable(phase));
        }
        QVERIFY(QMetaObject::invokeMethod(&controller.connectionTest_, "phaseChanged", Qt::DirectConnection,
            Q_ARG(QString, QString("failed")), Q_ARG(int, 401), Q_ARG(int, 204), Q_ARG(qint64, 25)));
        emit controller.connectionTest_.failed("AUTH_FAILED");
        const auto status = controller.modelStatus_->text();
        QVERIFY(status.contains("AUTH_FAILED"));
        QVERIFY(status.contains("401"));
        QVERIFY(status.contains("204"));
        QVERIFY(status.contains("25"));
        QVERIFY(status.contains("failed"));
    }
    void cloudTestDiagnosticsAreTranslated()
    {
        QTranslator translator;
        QVERIFY(translator.load(QStringLiteral(":/i18n/ai-selection_en_US.qm")));
        qApp->installTranslator(&translator);
        const auto removeTranslator = qScopeGuard([&translator] { qApp->removeTranslator(&translator); });
        Controller controller(false);
        QVERIFY(QMetaObject::invokeMethod(&controller.connectionTest_, "phaseChanged", Qt::DirectConnection,
            Q_ARG(QString, QString("response_headers")), Q_ARG(int, 200), Q_ARG(int, 0), Q_ARG(qint64, 12)));
        QVERIFY(controller.modelStatus_->text().startsWith("Cloud test phase:"));
        emit controller.connectionTest_.failed("PROTOCOL_INVALID");
        QVERIFY(controller.modelStatus_->text().startsWith("Cloud test failed (PROTOCOL_INVALID)"));
    }
    void cloudNetworkFailureHints_data()
    {
        QTest::addColumn<bool>("english");
        QTest::addColumn<QString>("code");
        QTest::addColumn<QString>("hint");
        for (const bool english : {false, true}) {
            for (const auto &entry : QList<QStringList>{
                     {"CLOUD_DNS_FAILED", "域名解析失败", "DNS resolution failed"},
                     {"CLOUD_PROXY_FAILED", "代理连接或认证失败", "Proxy connection or authentication failed"},
                     {"CLOUD_TLS_FAILED", "TLS 安全连接失败", "TLS connection failed"},
                     {"CLOUD_CONNECTION_REFUSED", "服务器拒绝连接", "The server refused the connection"},
                     {"CLOUD_NETWORK_TIMEOUT", "连接超时", "The connection timed out"},
                     {"TASK_TIMEOUT", "请求处理超时", "The request timed out"},
                     {"CLOUD_UNAVAILABLE", "网络连接中断", "The network connection was interrupted"},
                     {"AUTH_FAILED", "服务拒绝认证", "The service rejected authentication"},
                     {"RATE_OR_QUOTA_LIMIT", "请求频率或额度受限", "Rate or quota limit reached"}})
                QTest::newRow(qPrintable(QString::number(english) + '-' + entry.first()))
                    << english << entry.first() << entry.at(english ? 2 : 1);
        }
    }
    void cloudNetworkFailureHints()
    {
        QFETCH(bool, english);
        QFETCH(QString, code);
        QFETCH(QString, hint);
        QTranslator translator;
        const auto removeTranslator = qScopeGuard([&translator] { qApp->removeTranslator(&translator); });
        if (english) {
            QVERIFY(translator.load(QStringLiteral(":/i18n/ai-selection_en_US.qm")));
            QVERIFY(qApp->installTranslator(&translator));
        }
        Controller controller(true);
        emit controller.connectionTest_.phaseChanged("failed", 0, 3, 10088);
        emit controller.connectionTest_.failed(code);
        const auto status = controller.modelStatus_->text();
        QVERIFY2(status.contains(hint), qPrintable(status));
        QVERIFY(status.contains(code));
        QVERIFY(status.contains("10088"));
        QVERIFY(!status.contains(english ? "Check the endpoint, model, key, quota" : "检查地址、模型、Key、余额"));
        if (code == "CLOUD_DNS_FAILED")
            QVERIFY(status.contains(english ? "not yet verified" : "尚未验证"));
    }
    void cloudTestPhaseDescriptions_data()
    {
        QTest::addColumn<QString>("language");
        QTest::addColumn<QString>("phase");
        QTest::addColumn<QString>("label");
        for (const auto &language : {QString("zh_CN"), QString("en_US")}) {
            const bool english = language == "en_US";
            for (const auto &entry : QList<QStringList>{
                     {"validated", "配置校验通过", "Configuration validated"},
                     {"request_started", "正在连接服务", "Connecting to service"},
                     {"response_headers", "已收到响应头", "Response headers received"},
                     {"streaming", "正在接收模型输出", "Receiving model output"},
                     {"completed", "测试完成", "Test completed"},
                     {"failed", "测试失败", "Test failed"}}) {
                QTest::newRow(qPrintable(language + '-' + entry.at(0))) << language << entry.at(0) << entry.at(english ? 2 : 1);
            }
        }
    }
    void cloudTestPhaseDescriptions()
    {
        QFETCH(QString, language);
        QFETCH(QString, phase);
        QFETCH(QString, label);
        QTranslator translator;
        const auto removeTranslator = qScopeGuard([&translator] { qApp->removeTranslator(&translator); });
        if (language == "en_US") {
            QVERIFY(translator.load(QStringLiteral(":/i18n/ai-selection_en_US.qm")));
            QVERIFY(qApp->installTranslator(&translator));
        }
        Controller controller(true);
        emit controller.connectionTest_.phaseChanged(phase, 200, 0, 12);
        QVERIFY2(controller.modelStatus_->text().contains(label), qPrintable(controller.modelStatus_->text()));
        QVERIFY(controller.modelStatus_->text().contains(phase));
        emit controller.connectionTest_.failed("PROTOCOL_INVALID");
        QVERIFY2(controller.modelStatus_->text().contains(label), qPrintable(controller.modelStatus_->text()));
        QVERIFY(controller.modelStatus_->text().contains("PROTOCOL_INVALID"));
    }
    void settingsTargetsPreserveDraftAndWritebackGuard()
    {
        Controller controller(false);
        controller.showSettings(Controller::SettingsPage::Model);
        controller.keyInput_->setText("synthetic-unsaved-key");
        auto *navigation = controller.window_.findChild<QListWidget *>("settingsNavigation");
        QCOMPARE(navigation->currentRow(), 3);
        controller.showSettings(Controller::SettingsPage::Skills);
        QTRY_VERIFY(controller.window_.findChild<FeatureSettings *>());
        controller.showSettings(Controller::SettingsPage::Privacy);
        QCOMPARE(navigation->currentRow(), 4);
        QCOMPARE(controller.keyInput_->text(), "synthetic-unsaved-key");
        controller.writeTransaction_ = "synthetic-pending-writeback";
        controller.showSettings(Controller::SettingsPage::Model);
        QCOMPARE(navigation->currentRow(), 4);
        QCOMPARE(controller.keyInput_->text(), "synthetic-unsaved-key");
        controller.writeTransaction_.clear();
    }
    void cancellingUnvisitedSkillsDoesNotInitialize()
    {
        Controller controller(false);
        controller.showSettings();
        QVERIFY(!controller.window_.findChild<FeatureSettings *>());
        controller.window_.findChild<QPushButton *>("cancelSettings")->click();
        QVERIFY(!controller.window_.findChild<FeatureSettings *>());
        QVERIFY(!controller.window_.isVisible());
    }
    void wpsLateCapabilitiesPreserveCapture_data()
    {
        QTest::addColumn<QString>("stage");
        QTest::newRow("pending-candidate") << QString("pending");
        QTest::newRow("ready-snapshot") << QString("ready");
        QTest::newRow("result-panel") << QString("result");
    }
    void wpsLateCapabilitiesPreserveCapture()
    {
        QFETCH(QString, stage);
        Controller controller(false);
        controller.enabled_->setChecked(true);
        controller.captureEnabled_ = true;
        controller.generation_ = "synthetic-agent";
        controller.session_ = "synthetic-session";
        int descriptors[2];
        QVERIFY(socketpair(AF_UNIX, SOCK_STREAM, 0, descriptors) == 0);
        controller.channel_ = new Channel(descriptors[0], &controller);
        Channel peer(descriptors[1]);
        QSignalSpy messages(&peer, &Channel::messageReceived);
        auto selection = wpsSnapshot();
        selection.insert("session_generation", controller.session_);
        selection.insert("candidate_id", "synthetic-wps-candidate");
        controller.message(envelope("Candidate", controller.generation_, {{"session_generation", controller.session_},
            {"candidate_id", "synthetic-wps-candidate"}, {"capture_route", "wps-writer-primary"}}));
        if (stage != "pending") controller.message(envelope("SelectionReady", controller.generation_, selection));
        if (stage == "result") controller.generate("问 AI");
        const auto anchor = controller.anchor_;
        const auto panel = controller.result_;
        controller.message(envelope("Capabilities", controller.generation_, {{"atspi", true}}));
        QCOMPARE(controller.session_, QString("synthetic-session"));
        QCOMPARE(controller.anchor_, anchor);
        QCOMPARE(controller.result_, panel);
        if (stage == "pending") {
            QCOMPARE(controller.pendingCandidate_, QString("synthetic-wps-candidate"));
            controller.message(envelope("SelectionReady", controller.generation_, selection));
        }
        QCOMPARE(controller.snapshot_, selection);
        QVERIFY(controller.pendingCandidate_.isEmpty() && controller.pendingCaptureRoute_.isEmpty());
        if (stage != "result") QVERIFY(controller.anchor_);
        QCoreApplication::processEvents();
        QVERIFY(messages.isEmpty());
        QVERIFY(requests_.isEmpty());
    }
    void ordinaryLateCapabilitiesStillReset_data()
    {
        QTest::addColumn<bool>("ready");
        QTest::newRow("pending-candidate") << false;
        QTest::newRow("ready-snapshot") << true;
    }
    void ordinaryLateCapabilitiesStillReset()
    {
        QFETCH(bool, ready);
        Controller controller(false);
        controller.enabled_->setChecked(true);
        controller.captureEnabled_ = true;
        controller.generation_ = "synthetic-agent";
        controller.session_ = "synthetic-session";
        controller.message(envelope("Candidate", controller.generation_, {{"session_generation", controller.session_},
            {"candidate_id", "synthetic-candidate"}}));
        if (ready) {
            auto selection = snapshot();
            selection.insert("session_generation", controller.session_);
            selection.insert("candidate_id", controller.pendingCandidate_);
            controller.message(envelope("SelectionReady", controller.generation_, selection));
        }
        controller.message(envelope("Capabilities", controller.generation_, {{"atspi", true}}));
        QVERIFY(controller.session_ != "synthetic-session");
        QVERIFY(controller.pendingCandidate_.isEmpty() && controller.snapshot_.isEmpty() && !controller.anchor_);
    }
    void wpsRouteClearedWithPendingCandidate_data()
    {
        QTest::addColumn<QString>("event");
        for (const auto &event : {"SelectionRejected", "TargetInvalidated", "OutsideClick", "SessionUnavailable",
                 "OverlayDismissed", "dismiss", "policy", "ordinary-candidate"})
            QTest::newRow(event) << QString(event);
    }
    void wpsRouteClearedWithPendingCandidate()
    {
        QFETCH(QString, event);
        Controller controller(false);
        controller.generation_ = "synthetic-agent";
        controller.session_ = "synthetic-session";
        if (event == "ordinary-candidate") {
            controller.anchor(snapshot());
            controller.generate("问 AI");
        }
        controller.message(envelope("Candidate", controller.generation_, {{"session_generation", controller.session_},
            {"candidate_id", "synthetic-wps-candidate"}, {"capture_route", "wps-writer-primary"}}));
        if (event == "dismiss") controller.dismiss();
        else if (event == "policy") controller.updatePolicy();
        else if (event == "ordinary-candidate")
            controller.message(envelope("Candidate", controller.generation_, {{"session_generation", controller.session_},
                {"candidate_id", "synthetic-ordinary-candidate"}}));
        else controller.message(envelope(event, controller.generation_, {{"session_generation", controller.session_},
            {"candidate_id", "synthetic-wps-candidate"}, {"error", "SELECT_UNAVAILABLE"}}));
        QVERIFY(controller.pendingCaptureRoute_.isEmpty());
        const auto session = controller.session_;
        controller.message(envelope("Capabilities", controller.generation_, {{"atspi", true}}));
        QVERIFY(controller.session_ != session);
        QVERIFY(controller.pendingCandidate_.isEmpty());
    }
    void readOnlySnapshotsRejectFcitxCapability_data()
    {
        QTest::addColumn<bool>("readOnly");
        QTest::addColumn<bool>("writer");
        QTest::newRow("ordinary-writable") << false << false;
        QTest::newRow("ordinary-read-only") << true << false;
        QTest::newRow("wps-read-only") << true << true;
    }
    void readOnlySnapshotsRejectFcitxCapability()
    {
        QFETCH(bool, readOnly);
        QFETCH(bool, writer);
        Controller controller(false);
        controller.generation_ = "synthetic-agent";
        controller.session_ = "synthetic-session";
        auto selection = writer ? wpsSnapshot() : snapshot();
        selection.insert("selection_id", "synthetic-selection");
        selection.insert("read_only", readOnly);
        controller.anchor(selection);
        controller.message(envelope("FcitxCapability", controller.generation_, {{"session_generation", controller.session_},
            {"selection_id", "synthetic-selection"}, {"available", true}}));
        QCOMPARE(controller.fcitxAvailable_, !readOnly);
        controller.generate("问 AI");
        controller.result_->finish("synthetic-result", "done");
        controller.message(envelope("FcitxCapability", controller.generation_, {{"session_generation", controller.session_},
            {"selection_id", "synthetic-selection"}, {"available", true}}));
        QCOMPARE(controller.fcitxAvailable_, !readOnly);
        QCOMPARE(controller.result_->findChild<QPushButton *>("fcitxWriteback")->isEnabled(), !readOnly);
    }
    void readOnlyWritebackRejectedWithoutDialog_data()
    {
        QTest::addColumn<bool>("writer");
        QTest::newRow("ordinary-read-only") << false;
        QTest::newRow("wps-read-only") << true;
    }
    void readOnlyWritebackRejectedWithoutDialog()
    {
        QFETCH(bool, writer);
        Controller controller(false);
        int descriptors[2];
        QVERIFY(socketpair(AF_UNIX, SOCK_STREAM, 0, descriptors) == 0);
        controller.channel_ = new Channel(descriptors[0], &controller);
        Channel peer(descriptors[1]);
        QSignalSpy messages(&peer, &Channel::messageReceived);
        controller.generation_ = "synthetic-agent";
        controller.session_ = "synthetic-session";
        auto selection = writer ? wpsSnapshot() : snapshot();
        selection.insert("read_only", true);
        controller.anchor(selection);
        controller.generate("问 AI");
        controller.effectiveSelection_ = selection.value("text").toString();
        controller.fcitxAvailable_ = true;
        controller.result_->finish("synthetic-result", "done");
        int confirmations = 0;
        QTimer response;
        connect(&response, &QTimer::timeout, this, [&] {
            if (auto *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                ++confirmations;
                dialog->button(QMessageBox::No)->click();
            }
        });
        response.start(10);
        controller.writeback("synthetic-result");
        QCOMPARE(confirmations, 0);
        QVERIFY(controller.writeTransaction_.isEmpty());
        QCoreApplication::processEvents();
        QVERIFY(messages.isEmpty());
    }
    void atspiUnavailableKeepsCompatibilityEnabled_data()
    {
        QTest::addColumn<bool>("explicitError");
        QTest::newRow("unavailable") << false;
        QTest::newRow("unavailable-with-error") << true;
    }
    void atspiUnavailableKeepsCompatibilityEnabled()
    {
        QFETCH(bool, explicitError);
        Controller controller(false);
        controller.enabled_->setChecked(true);
        controller.captureEnabled_ = true;
        controller.generation_ = "synthetic-agent";
        QJsonObject payload{{"atspi", false}};
        if (explicitError) payload.insert("error", "ATSPI_UNAVAILABLE");
        controller.message(envelope("Capabilities", controller.generation_, payload));
        QVERIFY(controller.enabled_->isChecked());
        QVERIFY(controller.status_->text().contains(QStringLiteral("兼容取词仍可能可用")));
        QVERIFY(!controller.status_->text().contains(QStringLiteral("划词已关闭")));
    }
    void uosExperimentBlocksModelAndWriteback_data()
    {
        QTest::addColumn<bool>("writer");
        QTest::newRow("ordinary") << false;
        QTest::newRow("wps-writer") << true;
    }
    void uosExperimentBlocksModelAndWriteback()
    {
        QFETCH(bool, writer);
        Controller controller(false, nullptr, "x11", true);
        controller.preferences_.primaryCompatibility = true;
        controller.preferences_.primaryCompatibilityAcknowledged = true;
        controller.anchor(writer ? wpsSnapshot() : snapshot());
        controller.generate("解释");
        QTest::qWait(100);
        QVERIFY(requests_.isEmpty());
        QVERIFY(!controller.conversation_.active());
        QVERIFY(controller.result_);
        QVERIFY(controller.result_->findChild<QLabel *>("resultStatus")->text().contains(QStringLiteral("禁止模型请求")));
        int descriptors[2];
        QVERIFY(socketpair(AF_UNIX, SOCK_STREAM, 0, descriptors) == 0);
        controller.channel_ = new Channel(descriptors[0], &controller);
        Channel peer(descriptors[1]);
        QSignalSpy messages(&peer, &Channel::messageReceived);
        controller.generation_ = "synthetic-agent";
        controller.session_ = "synthetic-session";
        controller.fcitxAvailable_ = true;
        controller.fcitxWriteback_->setChecked(true);
        controller.writebackEnabled_ = true;
        controller.effectiveSelection_ = controller.snapshot_.value("text").toString();
        int confirmations = 0;
        QTimer response;
        connect(&response, &QTimer::timeout, this, [&] {
            auto *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            if (dialog) { ++confirmations; dialog->button(QMessageBox::No)->click(); }
        });
        response.start(10);
        controller.writeback("synthetic-result");
        response.stop();
        QVERIFY(controller.writeTransaction_.isEmpty());
        QCOMPARE(confirmations, 0);
        QCoreApplication::processEvents();
        QVERIFY(messages.isEmpty());
        QVERIFY(!QApplication::activeModalWidget());
    }
    void uosExperimentBlocksConnectionTestAndLateCapabilityReset()
    {
        Controller controller(false, nullptr, "x11", true);
        controller.settings_.setValue("cloud/endpoint", QString("https://127.0.0.1:%1/v1/responses").arg(server_.serverPort()));
        controller.cloudKey_ = "synthetic-key";
        controller.test_->click();
        QVERIFY(controller.modelStatus_->text().contains(QStringLiteral("禁止模型请求")));
        QTest::qWait(100);
        QVERIFY(requests_.isEmpty());
        controller.generation_ = "synthetic-agent";
        controller.session_ = "synthetic-session";
        controller.anchor(snapshot());
        controller.message(envelope("Capabilities", controller.generation_, {{"atspi", true}}));
        QCOMPARE(controller.session_, QString("synthetic-session"));
        QVERIFY(controller.anchor_);
        controller.message(envelope("FcitxCapability", controller.generation_, {{"available", true},
            {"session_generation", controller.session_}}));
        QVERIFY(!controller.fcitxAvailable_);
    }
    void fcitxExplicitClickOneShotWithoutDialog()
    {
        Controller controller(false);
        int descriptors[2];
        QVERIFY(socketpair(AF_UNIX, SOCK_STREAM, 0, descriptors) == 0);
        controller.channel_ = new Channel(descriptors[0], &controller);
        Channel peer(descriptors[1]);
        QSignalSpy messages(&peer, &Channel::messageReceived);
        controller.generation_ = "synthetic-agent";
        controller.session_ = "synthetic-session";
        auto selection = snapshot();
        selection.insert("selection_id", "synthetic-selection");
        controller.anchor(selection);
        controller.generate("问 AI");
        controller.effectiveSelection_ = selection.value("text").toString();
        controller.fcitxAvailable_ = true;
        controller.result_->setWritebackAvailable(true);
        controller.result_->finish("synthetic-result", "done");
        int confirmations = 0;
        QTimer response;
        connect(&response, &QTimer::timeout, this, [&] {
            auto *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            if (!dialog) return;
            ++confirmations;
            dialog->button(QMessageBox::No)->click();
        });
        response.start(10);
        QTest::mouseClick(controller.result_->findChild<QPushButton *>("fcitxWriteback"), Qt::LeftButton);
        const auto transaction = controller.writeTransaction_;
        QVERIFY(!transaction.isEmpty());
        auto countCommits = [&] {
            int count = 0;
            for (const auto &row : messages)
                if (row.first().toJsonObject().value("type") == "FcitxCommit") ++count;
            return count;
        };
        QTRY_COMPARE(countCommits(), 1);
        int commits = 0;
        for (const auto &row : messages) {
            const auto message = row.first().toJsonObject();
            if (message.value("type") == "FcitxCommit") {
                ++commits;
                QCOMPARE(message.value("payload").toObject().value("text").toString(), "synthetic-result");
            }
        }
        QCOMPARE(commits, 1);
        controller.writeback("must-not-repeat");
        QCOMPARE(confirmations, 0);
        controller.message(envelope("FcitxOutcome", controller.generation_, {{"transaction_id", transaction}, {"code", "COMMIT_SENT"}}));
        QVERIFY(!controller.fcitxAvailable_ && controller.writeTransaction_.isEmpty());
        QVERIFY(controller.result_->findChild<QLabel *>("resultStatus")->text().contains(QStringLiteral("不代表编辑成功确认")));
        controller.writeback("must-not-repeat");
        QCOMPARE(confirmations, 0);
        response.stop();
        controller.fcitxAvailable_ = false;
        controller.writeback("must-not-submit");
        QVERIFY(controller.writeTransaction_.isEmpty());
        QTest::qWait(250);
        QCOMPARE(countCommits(), 1);
    }
    void lateFcitxCapabilityAfterWritebackTerminalIsIgnored_data()
    {
        QTest::addColumn<QString>("outcome");
        QTest::newRow("sent") << QStringLiteral("COMMIT_SENT");
        QTest::newRow("unknown") << QStringLiteral("OUTCOME_UNKNOWN");
    }
    void lateFcitxCapabilityAfterWritebackTerminalIsIgnored()
    {
        QFETCH(QString, outcome);
        Controller controller(false);
        int descriptors[2];
        QVERIFY(socketpair(AF_UNIX, SOCK_STREAM, 0, descriptors) == 0);
        controller.channel_ = new Channel(descriptors[0], &controller);
        Channel peer(descriptors[1]);
        QSignalSpy messages(&peer, &Channel::messageReceived);
        controller.generation_ = "synthetic-agent";
        controller.session_ = "synthetic-session";
        auto selection = wpsSnapshot();
        selection.insert("selection_id", "synthetic-wps-selection");
        selection.insert("session_generation", controller.session_);
        controller.anchor(selection);
        controller.generate("问 AI");
        controller.effectiveSelection_ = selection.value("text").toString();
        controller.message(envelope("FcitxCapability", controller.generation_,
            {{"available", true}, {"compatibility", true}, {"session_generation", controller.session_},
                {"selection_id", selection.value("selection_id")} }));
        controller.result_->finish("synthetic-result", "done");
        auto *button = controller.result_->findChild<QPushButton *>("fcitxWriteback");
        QVERIFY(button && button->isEnabled());
        int confirmations = 0;
        QTimer response;
        connect(&response, &QTimer::timeout, this, [&] {
            if (auto *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                ++confirmations;
                dialog->done(QMessageBox::No);
            }
        });
        response.start(10);
        QTest::mouseClick(button, Qt::LeftButton);
        response.stop();
        QCOMPARE(confirmations, 0);
        QTRY_VERIFY_WITH_TIMEOUT(!controller.writeTransaction_.isEmpty(), 500);
        auto commitCount = [&] {
            int count = 0;
            for (const auto &row : messages)
                if (row.first().toJsonObject().value("type") == "FcitxCommit") ++count;
            return count;
        };
        QTRY_COMPARE_WITH_TIMEOUT(commitCount(), 1, 1000);
        QString transaction;
        for (const auto &row : messages) {
            const auto message = row.first().toJsonObject();
            if (message.value("type") == "FcitxCommit")
                transaction = message.value("payload").toObject().value("transaction_id").toString();
        }
        controller.message(envelope("FcitxOutcome", controller.generation_,
            {{"transaction_id", transaction}, {"code", outcome}}));
        QVERIFY(!controller.fcitxAvailable_);
        controller.message(envelope("FcitxCapability", controller.generation_,
            {{"available", true}, {"compatibility", true}, {"session_generation", controller.session_},
                {"selection_id", selection.value("selection_id")} }));
        QVERIFY(!controller.fcitxAvailable_);
        QVERIFY(!button->isEnabled());
        controller.writeback("must-not-repeat");
        QTest::qWait(250);
        QCOMPARE(commitCount(), 1);
    }
    void invalidatedSelectionRejectsLateFcitxCapability_data()
    {
        QTest::addColumn<QString>("event");
        for (const auto &event : {"Candidate", "TargetInvalidated", "OutsideClick"})
            QTest::newRow(event) << QString::fromLatin1(event);
    }
    void invalidatedSelectionRejectsLateFcitxCapability()
    {
        QFETCH(QString, event);
        Controller controller(false);
        controller.generation_ = "synthetic-agent";
        controller.session_ = "synthetic-session";
        auto selection = wpsSnapshot();
        controller.anchor(selection);
        controller.generate("问 AI");
        controller.effectiveSelection_ = selection.value("text").toString();
        controller.result_->finish("synthetic-result", "done");
        const auto capability = envelope("FcitxCapability", controller.generation_,
            {{"available", true}, {"compatibility", true}, {"session_generation", controller.session_},
                {"selection_id", selection.value("selection_id")}});
        controller.message(capability);
        QVERIFY(controller.fcitxAvailable_);
        controller.message(envelope(event, controller.generation_,
            {{"session_generation", controller.session_}, {"candidate_id", "new-candidate"}}));
        controller.message(capability);
        QVERIFY(!controller.fcitxAvailable_);
        QVERIFY(!controller.result_->findChild<QPushButton *>("fcitxWriteback")->isEnabled());
        selection.insert("selection_id", "new-selection");
        controller.anchor(selection);
        controller.message(envelope("FcitxCapability", controller.generation_,
            {{"available", true}, {"compatibility", true}, {"session_generation", controller.session_},
                {"selection_id", selection.value("selection_id")}}));
        QVERIFY(controller.fcitxAvailable_);
    }
    void agentUnavailableAfterUnknownPreservesWritebackResult()
    {
        Controller controller(false);
        int descriptors[2];
        QVERIFY(socketpair(AF_UNIX, SOCK_STREAM, 0, descriptors) == 0);
        controller.channel_ = new Channel(descriptors[0], &controller);
        Channel peer(descriptors[1]);
        QSignalSpy messages(&peer, &Channel::messageReceived);
        controller.generation_ = "synthetic-agent";
        controller.session_ = "synthetic-session";
        auto selection = wpsSnapshot();
        selection.insert("selection_id", "synthetic-wps-selection");
        selection.insert("session_generation", controller.session_);
        controller.anchor(selection);
        controller.generate("问 AI");
        controller.effectiveSelection_ = selection.value("text").toString();
        controller.message(envelope("FcitxCapability", controller.generation_,
            {{"available", true}, {"compatibility", true}, {"session_generation", controller.session_},
                {"selection_id", selection.value("selection_id")} }));
        controller.result_->finish("synthetic-result", "done");
        auto *button = controller.result_->findChild<QPushButton *>("fcitxWriteback");
        QVERIFY(button && button->isEnabled());
        int confirmations = 0;
        QTimer response;
        connect(&response, &QTimer::timeout, this, [&] {
            if (auto *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                ++confirmations;
                dialog->done(QMessageBox::No);
            }
        });
        response.start(10);
        QTest::mouseClick(button, Qt::LeftButton);
        response.stop();
        QCOMPARE(confirmations, 0);
        QTRY_VERIFY_WITH_TIMEOUT(!controller.writeTransaction_.isEmpty(), 500);
        auto commitCount = [&] {
            int count = 0;
            for (const auto &row : messages)
                if (row.first().toJsonObject().value("type") == "FcitxCommit") ++count;
            return count;
        };
        QTRY_COMPARE_WITH_TIMEOUT(commitCount(), 1, 1000);
        QString transaction;
        for (const auto &row : messages) {
            const auto message = row.first().toJsonObject();
            if (message.value("type") == "FcitxCommit")
                transaction = message.value("payload").toObject().value("transaction_id").toString();
        }
        controller.message(envelope("FcitxOutcome", controller.generation_,
            {{"transaction_id", transaction}, {"code", "OUTCOME_UNKNOWN"}}));
        QVERIFY(controller.writeTransaction_.isEmpty());
        QVERIFY(controller.writebackTerminal_);
        auto *panel = controller.result_.data();
        const auto status = controller.result_->findChild<QLabel *>("resultStatus")->text();
        controller.agentUnavailable();
        QCOMPARE(controller.result_.data(), panel);
        QVERIFY(controller.result_->isVisible());
        QCOMPARE(controller.result_->findChild<QLabel *>("resultStatus")->text(), status);
        QVERIFY(status.contains(QStringLiteral("无法确认")));
    }
    void repeatedAgentUnavailablePreservesUnknownWritebackResult()
    {
        Controller controller(false);
        int descriptors[2];
        QVERIFY(socketpair(AF_UNIX, SOCK_STREAM, 0, descriptors) == 0);
        controller.channel_ = new Channel(descriptors[0], &controller);
        Channel peer(descriptors[1]);
        QSignalSpy messages(&peer, &Channel::messageReceived);
        controller.generation_ = "synthetic-agent";
        controller.session_ = "synthetic-session";
        auto selection = wpsSnapshot();
        selection.insert("selection_id", "synthetic-wps-selection");
        selection.insert("session_generation", controller.session_);
        controller.anchor(selection);
        controller.generate("问 AI");
        controller.effectiveSelection_ = selection.value("text").toString();
        controller.message(envelope("FcitxCapability", controller.generation_,
            {{"available", true}, {"compatibility", true}, {"session_generation", controller.session_},
                {"selection_id", selection.value("selection_id")} }));
        controller.result_->finish("synthetic-result", "done");
        auto *button = controller.result_->findChild<QPushButton *>("fcitxWriteback");
        QVERIFY(button && button->isEnabled());
        int confirmations = 0;
        QTimer response;
        connect(&response, &QTimer::timeout, this, [&] {
            if (auto *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                ++confirmations;
                dialog->done(QMessageBox::No);
            }
        });
        response.start(10);
        QTest::mouseClick(button, Qt::LeftButton);
        response.stop();
        QCOMPARE(confirmations, 0);
        QTRY_VERIFY_WITH_TIMEOUT(!controller.writeTransaction_.isEmpty(), 500);
        auto commitCount = [&] {
            int count = 0;
            for (const auto &row : messages)
                if (row.first().toJsonObject().value("type") == "FcitxCommit") ++count;
            return count;
        };
        QTRY_COMPARE_WITH_TIMEOUT(commitCount(), 1, 1000);
        auto *panel = controller.result_.data();
        controller.agentUnavailable();
        QVERIFY(panel && controller.result_ == panel);
        QVERIFY(controller.result_->isVisible());
        const auto status = controller.result_->findChild<QLabel *>("resultStatus")->text();
        QVERIFY(status.contains(QStringLiteral("无法确认")));
        controller.agentUnavailable();
        QVERIFY(controller.result_ == panel);
        QVERIFY(controller.result_->isVisible());
        QCOMPARE(controller.result_->findChild<QLabel *>("resultStatus")->text(), status);
        QCOMPARE(commitCount(), 1);
    }
    void writebackRequestsOriginalHostFocus_data()
    {
        QTest::addColumn<QString>("action");
        for (const auto &action : {"confirm", "invalidate", "external-focus"})
            QTest::newRow(action) << QString::fromLatin1(action);
    }
    void writebackRequestsOriginalHostFocus()
    {
        if (qEnvironmentVariable("AI_SELECTION_FOCUS_TEST") != "1" || QGuiApplication::platformName() != "xcb")
            QSKIP("Requires a private X11 display with an EWMH window manager");
        QFETCH(QString, action);
        Log::setLevel(Log::Level::Debug);
        const auto resetLogging = qScopeGuard([] { Log::setLevel(Log::Level::Off); });
        QTemporaryFile diagnostics;
        QVERIFY(diagnostics.open());
        std::fflush(stderr);
        const int previousError = ::dup(STDERR_FILENO);
        QVERIFY(previousError >= 0);
        const auto restoreError = qScopeGuard([&] {
            std::fflush(stderr);
            ::dup2(previousError, STDERR_FILENO);
            ::close(previousError);
        });
        QVERIFY(::dup2(diagnostics.handle(), STDERR_FILENO) >= 0);
        auto *connection = xcb_connect(nullptr, nullptr);
        QVERIFY(connection && !xcb_connection_has_error(connection));
        const auto disconnect = qScopeGuard([&] { xcb_disconnect(connection); });
        const auto root = xcb_setup_roots_iterator(xcb_get_setup(connection)).data->root;
        auto *reply = xcb_intern_atom_reply(connection, xcb_intern_atom(connection, false, 18, "_NET_ACTIVE_WINDOW"), nullptr);
        QVERIFY(reply);
        const auto activeAtom = reply->atom;
        free(reply);
        auto activeWindow = [&] {
            auto *property = xcb_get_property_reply(connection,
                xcb_get_property(connection, false, root, activeAtom, XCB_ATOM_WINDOW, 0, 1), nullptr);
            const auto active = property && xcb_get_property_value_length(property) == 4
                ? *static_cast<xcb_window_t *>(xcb_get_property_value(property)) : xcb_window_t(0);
            free(property);
            return active;
        };
        QProcess host;
        host.start(QCoreApplication::applicationDirPath() + "/selection-fixture", {"--embedded-shell"});
        const auto stopHost = qScopeGuard([&] { host.terminate(); host.waitForFinished(); });
        QVERIFY(host.waitForStarted());
        QVERIFY(host.waitForReadyRead());
        const auto hostId = host.readLine().trimmed().toUInt();
        QVERIFY(hostId);
        QTRY_VERIFY(host.canReadLine());
        const auto otherId = host.readLine().trimmed().toUInt();
        QVERIFY(otherId && otherId != hostId);
        Controller controller(false);
        int descriptors[2];
        QVERIFY(socketpair(AF_UNIX, SOCK_STREAM, 0, descriptors) == 0);
        controller.channel_ = new Channel(descriptors[0], &controller);
        Channel peer(descriptors[1]);
        QSignalSpy messages(&peer, &Channel::messageReceived);
        controller.generation_ = "synthetic-agent";
        controller.session_ = "synthetic-session";
        auto selection = wpsSnapshot();
        selection.insert("source_window", double(hostId));
        controller.anchor(selection);
        controller.generate("问 AI");
        controller.effectiveSelection_ = selection.value("text").toString();
        controller.fcitxAvailable_ = true;
        controller.fcitxCompatibility_ = true;
        controller.result_->finish("synthetic-result", "done");
        controller.result_->show();
        controller.result_->activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(controller.result_));
        QTRY_COMPARE(activeWindow(), xcb_window_t(controller.result_->winId()));
        if (action == "external-focus") {
            xcb_map_window(connection, otherId);
            xcb_flush(connection);
            QCOMPARE(QProcess::execute("xdotool", {"windowactivate", "--sync", QString::number(otherId)}), 0);
            QTRY_COMPARE(activeWindow(), otherId);
        }
        if (action == "invalidate") controller.fcitxAvailable_ = false;
        int confirmations = 0;
        QTimer reject;
        connect(&reject, &QTimer::timeout, this, [&] {
            if (auto *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                ++confirmations;
                dialog->done(QMessageBox::No);
            }
        });
        reject.start(10);
        controller.writeback("synthetic-result");
        reject.stop();
        QCOMPARE(confirmations, 0);
        std::fflush(stderr);
        diagnostics.seek(0);
        bool focusRequested = false;
        const auto diagnosticOutput = diagnostics.readAll();
        for (const auto &line : diagnosticOutput.split('\n')) {
            const auto record = QJsonDocument::fromJson(line).object();
            if (record.value("event") == "writeback.focus.request")
                focusRequested = record.value("success").toBool();
        }
        QVERIFY2(focusRequested == (action == "confirm"), diagnosticOutput.constData());
        if (action == "confirm") {
            QVERIFY(!controller.result_->isVisible());
            QVERIFY(controller.writeDispatch_.isActive());
            QTRY_COMPARE_WITH_TIMEOUT(activeWindow(), hostId, 1000);
            QTRY_VERIFY_WITH_TIMEOUT(!controller.writeDispatch_.isActive(), 1000);
            int commits = 0;
            for (const auto &row : messages)
                if (row.first().toJsonObject().value("type") == "FcitxCommit") ++commits;
            QCOMPARE(commits, 1);
        } else if (action == "external-focus") {
            QTest::qWait(300);
            QCOMPARE(activeWindow(), otherId);
            QVERIFY(!controller.writeTransaction_.isEmpty());
        } else {
            QTest::qWait(100);
            QVERIFY(activeWindow() != hostId);
            QVERIFY(controller.writeTransaction_.isEmpty());
            QVERIFY(controller.result_->isVisible());
        }
        if (action == "invalidate")
            for (const auto &row : messages)
                QVERIFY(row.first().toJsonObject().value("type") != "FcitxCommit");
    }
    void wpsReadOnlyCompatibilityCapabilityAllowsDelayedWriteback_data()
    {
        QTest::addColumn<QString>("action");
        for (const auto &action : {"success", "restore", "invalidate", "dismiss", "timeout", "unknown", "disconnect-before", "disconnect-after"})
            QTest::newRow(action) << QString::fromLatin1(action);
    }
    void wpsReadOnlyCompatibilityCapabilityAllowsDelayedWriteback()
    {
        QFETCH(QString, action);
        Controller controller(false);
        int descriptors[2];
        QVERIFY(socketpair(AF_UNIX, SOCK_STREAM, 0, descriptors) == 0);
        controller.channel_ = new Channel(descriptors[0], &controller);
        Channel peer(descriptors[1]);
        QSignalSpy messages(&peer, &Channel::messageReceived);
        controller.generation_ = "synthetic-agent";
        controller.session_ = "synthetic-session";
        auto selection = wpsSnapshot();
        selection.insert("selection_id", "synthetic-wps-selection");
        selection.insert("session_generation", controller.session_);
        controller.anchor(selection);
        controller.generate("问 AI");
        controller.effectiveSelection_ = selection.value("text").toString();
        controller.message(envelope("FcitxCapability", controller.generation_,
            {{"available", true}, {"compatibility", true}, {"session_generation", controller.session_},
                {"selection_id", selection.value("selection_id")} }));
        QVERIFY(controller.fcitxAvailable_);
        controller.result_->finish("synthetic-result", "done");
        auto *button = controller.result_->findChild<QPushButton *>("fcitxWriteback");
        QVERIFY(button && button->isEnabled());
        messages.clear();
        int confirmations = 0;
        QTimer response;
        connect(&response, &QTimer::timeout, this, [&] {
            if (auto *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                ++confirmations;
                dialog->done(QMessageBox::No);
            }
        });
        response.start(10);
        QTest::mouseClick(button, Qt::LeftButton);
        response.stop();
        QCOMPARE(confirmations, 0);
        QVERIFY(!controller.writeTransaction_.isEmpty());
        QVERIFY(!controller.result_->isVisible());
        const auto transaction = controller.writeTransaction_;
        if (action == "restore") {
            controller.restoreResult();
            controller.showSettings();
            QVERIFY(!controller.result_->isVisible());
            QVERIFY(!controller.window_.isVisible());
        } else if (action == "invalidate") {
            controller.message(envelope("TargetInvalidated", controller.generation_,
                {{"session_generation", controller.session_}}));
            QVERIFY(controller.writeTransaction_.isEmpty());
            QVERIFY(!controller.writeDispatch_.isActive());
            QVERIFY(controller.result_->isVisible());
        } else if (action == "disconnect-before") {
            controller.agentUnavailable();
            QVERIFY(controller.writeTransaction_.isEmpty());
            QVERIFY(controller.result_->isVisible());
            QVERIFY(controller.result_->findChild<QLabel *>("resultStatus")->text().contains(QStringLiteral("未提交")));
        } else if (action == "dismiss") {
            controller.dismiss();
            QVERIFY(!controller.result_);
        }
        auto commitCount = [&] {
            int count = 0;
            for (const auto &row : messages)
                if (row.first().toJsonObject().value("type") == "FcitxCommit") ++count;
            return count;
        };
        QTest::qWait(100);
        QCOMPARE(commitCount(), 0);
        if (action == "invalidate" || action == "dismiss" || action == "disconnect-before") {
            QTest::qWait(250);
            QCOMPARE(commitCount(), 0);
            return;
        }
        QTRY_COMPARE_WITH_TIMEOUT(commitCount(), 1, 1000);
        QVERIFY(controller.pendingWriteText_.isEmpty());
        for (const auto &row : messages) {
            const auto message = row.first().toJsonObject();
            if (message.value("type") != "FcitxCommit") continue;
            const auto payload = message.value("payload").toObject();
            QCOMPARE(payload.value("session_generation").toString(), controller.session_);
            QCOMPARE(payload.value("selection_id"), selection.value("selection_id"));
            QCOMPARE(payload.value("text").toString(), QStringLiteral("synthetic-result"));
        }
        if (action == "timeout") {
            controller.writeTimeout_.setInterval(10);
            QTRY_VERIFY(controller.writeTransaction_.isEmpty());
        } else if (action == "disconnect-after") {
            controller.agentUnavailable();
        } else {
            controller.message(envelope("FcitxOutcome", controller.generation_,
                {{"transaction_id", transaction}, {"code", action == "unknown" ? "OUTCOME_UNKNOWN" : "COMMIT_SENT"}}));
        }
        QVERIFY(controller.result_->isVisible());
        QVERIFY(!controller.fcitxAvailable_ && controller.writeTransaction_.isEmpty());
        QVERIFY(!button->isEnabled());
        const auto status = controller.result_->findChild<QLabel *>("resultStatus")->text();
        QVERIFY(status.contains(action == "timeout" || action == "unknown" || action == "disconnect-after"
            ? QStringLiteral("无法确认") : QStringLiteral("不代表编辑成功确认")));
        controller.writeback("must-not-repeat");
        QTest::qWait(250);
        QCOMPARE(commitCount(), 1);
    }
    void compatibilityEnabledSendsWithoutPopupAndCanBeDisabled_data()
    {
        QTest::addColumn<bool>("writer");
        QTest::newRow("ordinary") << false;
        QTest::newRow("wps-writer") << true;
    }
    void compatibilityEnabledSendsWithoutPopupAndCanBeDisabled()
    {
        QFETCH(bool, writer);
        Controller controller(false);
        controller.showSettings(Controller::SettingsPage::Privacy);
        QTRY_VERIFY(controller.window_.findChild<QCheckBox *>("primaryCompatibility"));
        QVERIFY(!controller.window_.findChild<QCheckBox *>("primaryCompatibilityAcknowledged"));
        auto selection = writer ? wpsSnapshot() : snapshot();
        selection.insert("selection_id", "synthetic-compatibility");
        selection.insert("capture_method", "primary-compat");
        selection.insert("privacy_verified", false);
        controller.anchor(selection);
        int confirmations = 0;
        QTimer reject;
        connect(&reject, &QTimer::timeout, this, [&] {
            if (auto *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                ++confirmations;
                dialog->done(QMessageBox::No);
            }
        });
        reject.start(10);
        controller.generate("解释");
        QTRY_COMPARE(requests_.size(), 1);
        QTRY_VERIFY(!controller.conversation_.active());
        QVERIFY(controller.preferences_.primaryCompatibilityAcknowledged);
        QVERIFY(!controller.result_->findChild<QLabel *>("compatibilityNotice")->isHidden());
        controller.request("问 AI", "Synthetic followup");
        QTRY_COMPARE(requests_.size(), 2);
        QTRY_VERIFY(!controller.conversation_.active());
        const auto followup = requests_.last().value("messages").toArray();
        QCOMPARE(followup.at(3).toObject().value("content").toString(), QString("Synthetic answer 1"));
        QVERIFY(followup.last().toObject().value("content").toString().contains("Synthetic followup"));
        selection.insert("selection_id", "synthetic-compatibility-new-selection");
        controller.anchor(selection);
        controller.generate("解释");
        QTRY_COMPARE(requests_.size(), 3);
        QTRY_VERIFY(!controller.conversation_.active());
        controller.dismiss();
        Controller restarted(false);
        QVERIFY(restarted.preferences_.primaryCompatibilityAcknowledged);
        restarted.anchor(selection);
        restarted.generate("解释");
        QTRY_COMPARE(requests_.size(), 4);
        QTRY_VERIFY(!restarted.conversation_.active());
        restarted.showSettings(Controller::SettingsPage::Privacy);
        QTRY_VERIFY(restarted.window_.findChild<QCheckBox *>("primaryCompatibility"));
        restarted.window_.findChild<QCheckBox *>("primaryCompatibility")->setChecked(false);
        restarted.window_.findChild<QPushButton *>("saveFeatureSettings")->click();
        QVERIFY(!restarted.preferences_.primaryCompatibility);
        QVERIFY(!restarted.preferences_.primaryCompatibilityAcknowledged);
        restarted.anchor(selection);
        restarted.generate("解释");
        QCOMPARE(requests_.size(), 4);
        QVERIFY(restarted.result_->findChild<QLabel *>("resultStatus")->text().contains(QStringLiteral("兼容取词已关闭")));
        restarted.dismiss();
        Controller disabled(false);
        QVERIFY(!disabled.preferences_.primaryCompatibilityAcknowledged);
        disabled.anchor(selection);
        disabled.generate("解释");
        QCOMPARE(requests_.size(), 4);
        QCOMPARE(confirmations, 0);
    }
    void compatibilityDisabledRejectsWithoutPopup_data()
    {
        QTest::addColumn<bool>("writer");
        QTest::newRow("ordinary") << false;
        QTest::newRow("wps-writer") << true;
    }
    void compatibilityDisabledRejectsWithoutPopup()
    {
        QFETCH(bool, writer);
        Controller controller(false);
        controller.preferences_.primaryCompatibility = false;
        controller.preferences_.primaryCompatibilityAcknowledged = false;
        auto selection = writer ? wpsSnapshot() : snapshot();
        selection.insert("capture_method", "primary-compat");
        controller.anchor(selection);
        int confirmations = 0;
        QTimer reject;
        connect(&reject, &QTimer::timeout, this, [&] {
            if (auto *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                ++confirmations;
                dialog->done(QMessageBox::No);
            }
        });
        reject.start(10);
        controller.generate("解释");
        QVERIFY(requests_.isEmpty() && !controller.preferences_.primaryCompatibilityAcknowledged);
        QVERIFY(!controller.conversation_.active());
        QCOMPARE(confirmations, 0);
        QVERIFY(controller.result_->findChild<QLabel *>("resultStatus")->text().contains(QStringLiteral("兼容取词已关闭")));
    }
    void compatibilityWithoutPopupDoesNotOverrideSensitivePolicy()
    {
        Controller controller(false);
        controller.preferences_.blockSensitive = true;
        auto selection = snapshot("sk-12345678901234567890");
        selection.insert("capture_method", "primary-compat");
        selection.insert("privacy", "LocalOnly");
        controller.anchor(selection);
        int confirmations = 0;
        QTimer reject;
        connect(&reject, &QTimer::timeout, this, [&] {
            if (auto *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                ++confirmations;
                dialog->done(QMessageBox::No);
            }
        });
        reject.start(10);
        controller.generate("解释");
        QCOMPARE(confirmations, 0);
        QVERIFY(controller.preferences_.primaryCompatibilityAcknowledged && requests_.isEmpty());
        QVERIFY(!controller.conversation_.active());
        QVERIFY(controller.result_->findChild<QLabel *>("resultStatus")->text().contains(QStringLiteral("隐私设置禁止")));
    }
    void compatibilityDoesNotRequireConsentPersistence()
    {
        Controller controller(false);
        const auto filename = controller.settings_.fileName();
        const auto directory = QFileInfo(filename).absolutePath();
        const auto filePermissions = QFile::permissions(filename);
        const auto directoryPermissions = QFile::permissions(directory);
        const auto cleanup = qScopeGuard([&] {
            QFile::setPermissions(directory, directoryPermissions);
            QFile::setPermissions(filename, filePermissions);
        });
        QVERIFY(QFile::setPermissions(filename, QFileDevice::ReadOwner));
        QVERIFY(QFile::setPermissions(directory, QFileDevice::ReadOwner | QFileDevice::ExeOwner));
        QVERIFY(!QFileInfo(filename).isWritable());
        auto selection = snapshot();
        selection.insert("capture_method", "primary-compat");
        controller.anchor(selection);
        int confirmations = 0;
        QTimer reject;
        connect(&reject, &QTimer::timeout, this, [&] {
            if (auto *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                ++confirmations;
                dialog->done(QMessageBox::No);
            }
        });
        reject.start(10);
        controller.generate("解释");
        QTRY_COMPARE(requests_.size(), 1);
        QTRY_VERIFY(!controller.conversation_.active());
        QCOMPARE(confirmations, 0);
        QVERIFY(controller.preferences_.primaryCompatibilityAcknowledged);
        QCOMPARE(controller.settings_.status(), QSettings::NoError);
    }
    void compatibilityEnabledDoesNotOverridePrivacy_data()
    {
        QTest::addColumn<bool>("cloudBlocked");
        QTest::addColumn<bool>("writer");
        QTest::newRow("cloud-uploads-disabled") << true << false;
        QTest::newRow("strict-sensitive-local") << false << false;
        QTest::newRow("wps-cloud-uploads-disabled") << true << true;
        QTest::newRow("wps-strict-sensitive-local") << false << true;
    }
    void compatibilityEnabledDoesNotOverridePrivacy()
    {
        QFETCH(bool, cloudBlocked);
        QFETCH(bool, writer);
        Controller controller(false);
        controller.preferences_.primaryCompatibilityAcknowledged = true;
        controller.preferences_.cloudUploads = !cloudBlocked;
        controller.preferences_.blockSensitive = !cloudBlocked;
        controller.settings_.setValue("ai/mode", cloudBlocked ? "cloud" : "local");
        auto selection = writer ? wpsSnapshot() : snapshot();
        selection.insert("capture_method", "primary-compat");
        if (!cloudBlocked) selection.insert("privacy", "LocalOnly");
        controller.anchor(selection);
        int confirmations = 0;
        QTimer reject;
        connect(&reject, &QTimer::timeout, this, [&] {
            if (auto *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                ++confirmations;
                dialog->done(QMessageBox::No);
            }
        });
        reject.start(10);
        controller.generate("解释");
        QVERIFY(requests_.isEmpty());
        QVERIFY(!controller.conversation_.active());
        QCOMPARE(confirmations, 0);
        QVERIFY(controller.result_->findChild<QLabel *>("resultStatus")->text().contains(QStringLiteral("隐私设置禁止")));
    }
    void wpsCompatibilityEnabledDoesNotOverrideCloudSensitivity_data()
    {
        QTest::addColumn<QString>("sensitive");
        QTest::newRow("local-only-privacy") << QString("privacy");
        QTest::newRow("sensitive-selection") << QString("selection");
        QTest::newRow("sensitive-question") << QString("question");
    }
    void wpsCompatibilityEnabledDoesNotOverrideCloudSensitivity()
    {
        QFETCH(QString, sensitive);
        Controller controller(false);
        controller.preferences_.primaryCompatibilityAcknowledged = true;
        controller.preferences_.blockSensitive = false;
        controller.preferences_.cloudUploads = true;
        controller.settings_.setValue("ai/mode", "cloud");
        controller.settings_.setValue("cloud/endpoint", QString("https://127.0.0.1:%1/v1/responses").arg(server_.serverPort()));
        auto selection = wpsSnapshot();
        if (sensitive == "privacy") selection.insert("privacy", "LocalOnly");
        if (sensitive == "selection") selection.insert("text", "sk-12345678901234567890");
        controller.anchor(selection);
        controller.generate("问 AI");
        int confirmations = 0;
        QTimer reject;
        connect(&reject, &QTimer::timeout, this, [&] {
            if (auto *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                ++confirmations;
                dialog->done(QMessageBox::No);
            }
        });
        reject.start(10);
        controller.request("问 AI", sensitive == "question" ? "sk-12345678901234567890" : "Synthetic question");
        QVERIFY(requests_.isEmpty());
        QVERIFY(!controller.conversation_.active());
        QCOMPARE(confirmations, 0);
        QVERIFY(controller.result_->findChild<QLabel *>("resultStatus")->text().contains(QStringLiteral("禁止发送云端")));
    }
    void optionalCloudConfirmationCancelsWithoutRequest_data()
    {
        QTest::addColumn<bool>("writer");
        QTest::newRow("ordinary") << false;
        QTest::newRow("wps-writer") << true;
    }
    void optionalCloudConfirmationCancelsWithoutRequest()
    {
        QFETCH(bool, writer);
        Controller controller(false);
        controller.preferences_.primaryCompatibilityAcknowledged = true;
        controller.settings_.setValue("ai/mode", "cloud");
        controller.settings_.setValue("cloud/endpoint", "https://127.0.0.1:1/responses");
        controller.cloudKey_ = "synthetic-confirmation-key";
        controller.preferences_.confirmCloud = true;
        bool answered = false;
        QTimer reject;
        reject.setSingleShot(true);
        connect(&reject, &QTimer::timeout, this, [&] {
            auto *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            if (dialog) { answered = true; dialog->done(QMessageBox::No); }
        });
        controller.anchor(writer ? wpsSnapshot() : snapshot());
        reject.start(0);
        controller.generate("解释");
        reject.stop();
        QVERIFY(answered);
        QVERIFY(!controller.conversation_.active());
        QVERIFY(requests_.isEmpty());
        QVERIFY(controller.result_->findChild<QLabel *>("resultStatus")->text().contains(QStringLiteral("未发送请求")));
    }
    void settingsDraftLeavesRunningPoliciesUntouched()
    {
        Controller controller(false);
        controller.showSettings();
        const bool capture = controller.captureEnabled_;
        const bool writeback = controller.writebackEnabled_;
        controller.enabled_->setChecked(!capture);
        controller.fcitxWriteback_->setChecked(!writeback);
        QVERIFY(controller.captureEnabled_ == capture);
        QVERIFY(controller.writebackEnabled_ == writeback);
        controller.window_.findChild<QPushButton *>("cancelSettings")->click();
        QCOMPARE(controller.enabled_->isChecked(), capture);
        QCOMPARE(controller.fcitxWriteback_->isChecked(), writeback);
        controller.showSettings();
        controller.enabled_->setChecked(!capture);
        controller.fcitxWriteback_->setChecked(!writeback);
        controller.saveSettingsDraft(false);
        QCOMPARE(controller.captureEnabled_, !capture);
        QCOMPARE(controller.writebackEnabled_, !writeback);
        QVERIFY(controller.window_.isVisible());
        QVERIFY(requests_.isEmpty());
    }
    void featureSettingsSaveAndPrivacyGates()
    {
        Controller controller(false);
        controller.showSettings();
        controller.window_.findChild<QListWidget *>("settingsNavigation")->setCurrentRow(2);
        QTRY_VERIFY(controller.window_.findChild<FeatureSettings *>("featureSettings"));
        auto *features = controller.window_.findChild<FeatureSettings *>("featureSettings");
        QVERIFY(features);
        features->findChild<QPlainTextEdit *>("promptTemplate")->setPlainText("Synthetic saved template");
        features->findChild<QPushButton *>("saveFeatureSettings")->click();
        QCOMPARE(controller.preferences_.templates.value("解释"), "Synthetic saved template");
        QCOMPARE(FeaturePreferences::load(controller.settings_).templates, controller.preferences_.templates);
        controller.preferences_.blockSensitive = true;
        controller.anchor(snapshot("sk-12345678901234567890"));
        controller.generate("解释");
        QVERIFY(!controller.conversation_.active());
        QVERIFY(controller.result_->findChild<QPushButton *>("copyResult")->isHidden());
        QVERIFY(controller.result_->findChild<QLabel *>("resultStatus")->text().contains(QStringLiteral("隐私")));
        QVERIFY(requests_.isEmpty());
        controller.dismiss();
        controller.settings_.setValue("ai/mode", "cloud");
        controller.settings_.setValue("cloud/endpoint", "https://127.0.0.1:1/responses");
        controller.cloudKey_ = "synthetic-upload-policy-key";
        controller.preferences_.cloudUploads = false;
        controller.anchor(snapshot());
        controller.generate("解释");
        QVERIFY(!controller.conversation_.active());
        QVERIFY(controller.result_->findChild<QLabel *>("resultStatus")->text().contains(QStringLiteral("隐私")));
        QVERIFY(requests_.isEmpty());
    }
    void configuredPromptReachesProviderAndGlobalDismisses()
    {
        Controller controller(false);
        controller.preferences_.templates.insert("解释", "Synthetic provider template");
        controller.anchor(snapshot());
        controller.generate("解释");
        QTRY_COMPARE(requests_.size(), 1);
        QTRY_VERIFY(controller.result_->findChild<QPushButton *>("copyResult")->isEnabled());
        QVERIFY(requests_.first().value("messages").toArray().last().toObject().value("content").toString().contains("Synthetic provider template"));
        controller.generation_ = "synthetic-agent";
        controller.message(envelope("OverlayDismissed", controller.generation_, {{"session_generation", controller.session_}}));
        QVERIFY(!controller.result_ && controller.snapshot_.isEmpty());
    }
    void initTestCase()
    {
        QVERIFY(server_.listen(QHostAddress::LocalHost));
        connect(&server_, &QTcpServer::newConnection, this, [this] {
            while (server_.hasPendingConnections()) {
                auto *socket = server_.nextPendingConnection();
                const auto buffer = std::make_shared<QByteArray>();
                const auto handled = std::make_shared<bool>(false);
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
                connect(socket, &QTcpSocket::readyRead, this, [this, socket, buffer, handled] {
                    buffer->append(socket->readAll());
                    if (*handled) return;
                    const auto boundary = buffer->indexOf("\r\n\r\n");
                    if (boundary < 0) return;
                    qsizetype length = -1;
                    for (const auto &line : buffer->left(boundary).split(char(10)))
                        if (line.toLower().startsWith("content-length:")) length = line.mid(15).trimmed().toLongLong();
                    if (length < 0 || buffer->size() < boundary + 4 + length) return;
                    *handled = true;
                    requests_.append(QJsonDocument::fromJson(buffer->mid(boundary + 4, length)).object());
                    pending_ = socket;
                    if (automatic_) respond(QStringLiteral("Synthetic answer %1").arg(requests_.size()));
                });
            }
        });
    }
    void init()
    {
        requests_.clear();
        automatic_ = true;
        configure(server_.serverPort());
    }
    void prototypeMenuKeepsAnchorAndTogglesWithoutRequest()
    {
        Controller controller(false);
        controller.anchor(snapshot());
        auto *anchor = qobject_cast<QPushButton *>(controller.anchor_.data());
        QVERIFY(anchor);
        QCOMPARE(anchor->size(), QSize(42, 42));
        anchor->click();
        QVERIFY(controller.menu_ && controller.menu_->isVisible());
        QVERIFY(anchor->isVisible());
        QVERIFY(!anchor->geometry().intersects(controller.menu_->geometry()));
        const QPoint anchorOffset = anchor->pos() - controller.menu_->pos();
        auto *handle = controller.menu_->findChild<QPushButton *>("dragHandle");
        QTest::mousePress(handle, Qt::LeftButton);
        const auto global = handle->mapToGlobal(handle->rect().center()) + QPoint(40, 25);
        QMouseEvent move(QEvent::MouseMove, handle->mapFromGlobal(global), global,
            Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(handle, &move);
        QCOMPARE(anchor->pos() - controller.menu_->pos(), anchorOffset);
        QTest::mouseRelease(handle, Qt::LeftButton);
        const auto geometry = QGuiApplication::primaryScreen()->availableGeometry();
        QVERIFY(geometry.contains(anchor->geometry()));
        QVERIFY(geometry.contains(controller.menu_->geometry()));
        anchor->click();
        QVERIFY(!controller.menu_);
        QVERIFY(controller.anchor_ && anchor->isVisible());
        anchor->click();
        QVERIFY(controller.menu_ && controller.menu_->isVisible());
        QVERIFY(requests_.isEmpty());
        controller.dismiss();
        QVERIFY(!controller.anchor_ && !controller.menu_);
    }
    void menuConversationAndRegeneration()
    {
        Controller controller(false);
        QCOMPARE(controller.settings_.value("ai/mode").toString(), QStringLiteral("local"));
        QCOMPARE(controller.settings_.value("local/endpoint").toString(), QString("http://127.0.0.1:%1/api/chat").arg(server_.serverPort()));
        controller.anchor(snapshot());
        qobject_cast<QPushButton *>(controller.anchor_.data())->click();
        QVERIFY(controller.menu_ && controller.menu_->isVisible());
        QVERIFY(requests_.isEmpty());
        button(controller.menu_, QStringLiteral("解释"))->click();
        QTRY_VERIFY_WITH_TIMEOUT(requests_.size() == 1 || !controller.conversation_.active(), 4000);
        QVERIFY2(!requests_.isEmpty(), qPrintable(controller.result_ ? controller.result_->findChild<QLabel *>("resultStatus")->text() : QStringLiteral("result panel missing")));
        QTRY_VERIFY(controller.result_->findChild<QPushButton *>("copyResult")->isEnabled());
        QVERIFY(!button(controller.result_, QStringLiteral("替换")));
        QVERIFY(!button(controller.result_, QStringLiteral("插入")));
        button(controller.result_, QStringLiteral("继续问 AI"))->click();
        QCOMPARE(requests_.size(), 1);
        controller.result_->findChild<QPlainTextEdit *>("selectionQuestion")->setPlainText("Synthetic followup");
        controller.result_->findChild<QPushButton *>("sendQuestion")->click();
        QTRY_COMPARE(requests_.size(), 2);
        QTRY_VERIFY(controller.result_->findChild<QPushButton *>("copyResult")->isEnabled());
        const auto followup = requests_.at(1).value("messages").toArray();
        QCOMPARE(followup.size(), 5);
        QCOMPARE(followup.at(3).toObject().value("content").toString(), "Synthetic answer 1");
        QVERIFY(followup.last().toObject().value("content").toString().contains("Synthetic followup"));
        QCOMPARE(controller.result_->findChild<QComboBox *>("resultSkill")->currentData().toString(), QStringLiteral("问 AI"));
        controller.result_->findChild<QPushButton *>("regenerateResult")->click();
        QTRY_COMPARE(requests_.size(), 3);
        QTRY_VERIFY(controller.result_->findChild<QPushButton *>("copyResult")->isEnabled());
        QCOMPARE(requests_.at(2), requests_.at(1));
        controller.result_->findChild<QPlainTextEdit *>("selectionQuestion")->setPlainText("Another synthetic followup");
        controller.result_->findChild<QPushButton *>("sendQuestion")->click();
        QTRY_COMPARE(requests_.size(), 4);
        QTRY_VERIFY(controller.result_->findChild<QPushButton *>("copyResult")->isEnabled());
        const auto next = QJsonDocument(requests_.last()).toJson();
        QVERIFY(next.contains("Synthetic answer 3"));
        QVERIFY(!next.contains("Synthetic answer 2"));
        controller.anchor(snapshot("New synthetic selection"));
        QVERIFY(!controller.result_ && !controller.conversation_.canRegenerate());
        controller.generate(QStringLiteral("问 AI"));
        QVERIFY(!controller.conversation_.active());
        QCOMPARE(requests_.size(), 4);
        controller.result_->findChild<QPlainTextEdit *>("selectionQuestion")->setPlainText("Fresh synthetic question");
        controller.result_->findChild<QPushButton *>("sendQuestion")->click();
        QTRY_COMPARE(requests_.size(), 5);
        QTRY_VERIFY(controller.result_->findChild<QPushButton *>("copyResult")->isEnabled());
        const auto fresh = QJsonDocument(requests_.last()).toJson();
        QVERIFY(fresh.contains("New synthetic selection"));
        QVERIFY(!fresh.contains("Synthetic answer"));
    }
    void panelTaskSwitchAndParametersUseSameSelection()
    {
        Controller controller(false);
        controller.anchor(snapshot());
        controller.generate("解释");
        auto *panel = controller.result_.data();
        auto *copy = panel->findChild<QPushButton *>("copyResult");
        QTRY_VERIFY(copy->isEnabled());
        auto *skill = panel->findChild<QComboBox *>("resultSkill");
        auto *target = panel->findChild<QComboBox *>("resultTranslationTarget");
        auto *tone = panel->findChild<QComboBox *>("resultPolishTone");
        QVERIFY(skill && target && tone);
        QCOMPARE(skill->count(), 6);
        skill->setCurrentIndex(skill->findData(QStringLiteral("翻译")));
        QTRY_COMPARE(requests_.size(), 2);
        QTRY_VERIFY(copy->isEnabled());
        QCOMPARE(controller.result_.data(), panel);
        QCOMPARE(requests_.last().value("messages").toArray().size(), 3);
        QVERIFY(QJsonDocument(requests_.last()).toJson().contains("Synthetic selected material"));
        QVERIFY(!target->isHidden() && tone->isHidden());
        target->setCurrentIndex(target->findData("en_US"));
        QTRY_COMPARE(requests_.size(), 3);
        QTRY_VERIFY(copy->isEnabled());
        QVERIFY(requests_.last().value("messages").toArray().last().toObject().value("content").toString().contains(QStringLiteral("目标语言：英语")));
        QVERIFY(!controller.settings_.contains("features/translationTarget"));
        panel->findChild<QPushButton *>("regenerateResult")->click();
        QTRY_COMPARE(requests_.size(), 4);
        QTRY_VERIFY(copy->isEnabled());
        QCOMPARE(requests_.at(3), requests_.at(2));
        skill->setCurrentIndex(skill->findData(QStringLiteral("润色")));
        QTRY_COMPARE(requests_.size(), 5);
        QTRY_VERIFY(copy->isEnabled());
        QVERIFY(target->isHidden() && !tone->isHidden());
        tone->setCurrentIndex(tone->findData("formal"));
        QTRY_COMPARE(requests_.size(), 6);
        QTRY_VERIFY(copy->isEnabled());
        QVERIFY(requests_.last().value("messages").toArray().last().toObject().value("content").toString().contains(QStringLiteral("正式")));
        QVERIFY(!controller.settings_.contains("features/polishTone"));
        skill->setCurrentIndex(skill->findData(QStringLiteral("问 AI")));
        QTest::qWait(30);
        QCOMPARE(requests_.size(), 6);
        QVERIFY(!copy->isEnabled());
        QVERIFY(!panel->findChild<QPushButton *>("regenerateResult")->isEnabled());
        auto *question = panel->findChild<QPlainTextEdit *>("selectionQuestion");
        QVERIFY(question->isVisible());
        question->setPlainText("Synthetic new task question");
        panel->findChild<QPushButton *>("sendQuestion")->click();
        QTRY_COMPARE(requests_.size(), 7);
        QTRY_VERIFY(copy->isEnabled());
        QCOMPARE(requests_.last().value("messages").toArray().size(), 3);
        question->setPlainText("Synthetic followup after switch");
        panel->findChild<QPushButton *>("sendQuestion")->click();
        QTRY_COMPARE(requests_.size(), 8);
        QTRY_VERIFY(copy->isEnabled());
        QCOMPARE(requests_.last().value("messages").toArray().at(3).toObject().value("content").toString(), "Synthetic answer 7");
    }
    void panelControlsLockedDuringGenerationAndWriteback()
    {
        automatic_ = false;
        Controller controller(false);
        controller.preferences_.translationTarget = "en_US";
        controller.preferences_.polishTone = "business";
        controller.anchor(snapshot());
        controller.generate("翻译");
        auto *panel = controller.result_.data();
        auto *skill = panel->findChild<QComboBox *>("resultSkill");
        auto *target = panel->findChild<QComboBox *>("resultTranslationTarget");
        auto *tone = panel->findChild<QComboBox *>("resultPolishTone");
        QVERIFY(skill && target && tone);
        QTRY_COMPARE(requests_.size(), 1);
        QCOMPARE(target->currentData().toString(), "en_US");
        QCOMPARE(tone->currentData().toString(), "business");
        QVERIFY(!skill->isEnabled() && !target->isEnabled() && !tone->isEnabled());
        respond("Synthetic complete");
        QTRY_VERIFY(skill->isEnabled());
        QVERIFY(target->isEnabled() && tone->isEnabled());
        panel->setWritebackPending(true);
        QVERIFY(!skill->isEnabled() && !target->isEnabled() && !tone->isEnabled());
        panel->setWritebackPending(false);
        QVERIFY(skill->isEnabled() && target->isEnabled() && tone->isEnabled());
    }
    void panelTaskSwitchPreservesModelPolicy_data()
    {
        QTest::addColumn<QString>("policy");
        for (const auto &policy : {"diagnostic", "experiment", "no-upload", "sensitive"})
            QTest::newRow(policy) << QString(policy);
    }
    void panelTaskSwitchPreservesModelPolicy()
    {
        QFETCH(QString, policy);
        Controller controller(policy == "diagnostic", nullptr, "x11", policy == "experiment");
        if (policy == "no-upload" || policy == "sensitive") {
            controller.settings_.setValue("ai/mode", "cloud");
            controller.settings_.setValue("cloud/endpoint", QString("https://127.0.0.1:%1/v1/responses").arg(server_.serverPort()));
            controller.cloudKey_ = "synthetic-not-a-real-key";
        }
        if (policy == "no-upload") controller.preferences_.cloudUploads = false;
        controller.anchor(snapshot(policy == "sensitive" ? "sk-12345678901234567890" : "Synthetic material"));
        controller.generate("问 AI");
        auto *panel = controller.result_.data();
        auto *skill = panel->findChild<QComboBox *>("resultSkill");
        QVERIFY(skill);
        skill->setCurrentIndex(skill->findData(QStringLiteral("翻译")));
        QVERIFY(!controller.conversation_.active());
        QVERIFY(skill->isEnabled());
        QVERIFY(!panel->findChild<QPushButton *>("copyResult")->isEnabled());
        const auto status = panel->findChild<QLabel *>("resultStatus")->text();
        QVERIFY2(status.contains(policy == "no-upload" ? QStringLiteral("隐私设置")
            : policy == "sensitive" ? QStringLiteral("敏感材料") : QStringLiteral("诊断模式")), qPrintable(status));
        QTest::qWait(30);
        QCOMPARE(requests_.size(), 0);
    }
    void panelReferenceExpansionAndRetryAfterTaskFailure()
    {
        Controller controller(false);
        const QString source = QStringLiteral("  Synthetic line one\n    中文🙂 line two  ");
        controller.anchor(snapshot(source));
        controller.generate("解释");
        auto *panel = controller.result_.data();
        auto *copy = panel->findChild<QPushButton *>("copyResult");
        QTRY_VERIFY(copy->isEnabled());
        auto *reference = panel->findChild<QPlainTextEdit *>("selectionReference");
        auto *expand = panel->findChild<QToolButton *>("expandReference");
        QVERIFY(expand);
        const auto collapsed = reference->maximumHeight();
        expand->click();
        QVERIFY(reference->maximumHeight() > collapsed);
        QCOMPARE(reference->toPlainText(), source);
        expand->click();
        QCOMPARE(reference->maximumHeight(), collapsed);
        auto *skill = panel->findChild<QComboBox *>("resultSkill");
        QVERIFY(skill->width() >= skill->fontMetrics().horizontalAdvance(skill->currentText()) + 60);
        QVERIFY(panel->width() <= 500);
        controller.settings_.setValue("ai/mode", "cloud");
        controller.cloudKey_.clear();
        skill->setCurrentIndex(skill->findData(QStringLiteral("翻译")));
        QVERIFY(skill->isEnabled());
        QVERIFY(!copy->isEnabled());
        QCOMPARE(requests_.size(), 1);
        controller.settings_.setValue("ai/mode", "local");
        panel->findChild<QPushButton *>("regenerateResult")->click();
        QTRY_COMPARE(requests_.size(), 2);
        QTRY_VERIFY(copy->isEnabled());
        QVERIFY(requests_.last().value("messages").toArray().last().toObject().value("content").toString().contains(QStringLiteral("翻译")));
    }
    void failureRetryAndCancelledReply()
    {
        automatic_ = false;
        Controller controller(false);
        controller.anchor(snapshot());
        controller.generate(QStringLiteral("总结"));
        QTRY_VERIFY2(requests_.size() == 1, qPrintable(controller.result_->findChild<QLabel *>("resultStatus")->text()));
        respond("Synthetic incomplete output", false);
        QTRY_VERIFY(!controller.conversation_.active());
        QVERIFY(!controller.result_->findChild<QPushButton *>("copyResult")->isEnabled());
        auto *retry = controller.result_->findChild<QPushButton *>("regenerateResult");
        QCOMPARE(retry->text(), QStringLiteral("重试"));
        retry->click();
        QTRY_COMPARE(requests_.size(), 2);
        QCOMPARE(requests_.first(), requests_.last());
        respond("Synthetic complete output");
        QTRY_VERIFY(controller.result_->findChild<QPushButton *>("copyResult")->isEnabled());
        retry->click();
        QTRY_COMPARE(requests_.size(), 3);
        controller.result_->findChild<QPushButton *>("stopGeneration")->click();
        QVERIFY(!controller.conversation_.active());
        QVERIFY(!controller.result_->findChild<QPushButton *>("copyResult")->isEnabled());
        controller.anchor(snapshot("Replacement synthetic material"));
        if (pending_ && pending_->state() == QAbstractSocket::ConnectedState) respond("Stale synthetic answer");
        QTest::qWait(50);
        QVERIFY(!controller.result_ && controller.anchor_);
        QVERIFY(!controller.conversation_.active() && !controller.conversation_.canRegenerate());
    }
    void hiddenRestoreAndSettings()
    {
        Controller controller(false);
        controller.anchor(snapshot());
        controller.menu();
        button(controller.menu_, QStringLiteral("更多"))->click();
        button(controller.menu_, QStringLiteral("对此应用隐藏"))->click();
        QVERIFY(!controller.menu_ && controller.hidden_.contains("/synthetic/scope-editor"));
        QCOMPARE(controller.settings_.value("hidden/executables").toStringList(), controller.hidden_);
        controller.showSettings();
        QCOMPARE(controller.hiddenList_->item(0)->text(), QStringLiteral("scope-editor\n/synthetic/scope-editor"));
        QCOMPARE(controller.hiddenList_->item(0)->data(Qt::UserRole).toString(), QStringLiteral("/synthetic/scope-editor"));
        controller.hiddenList_->setCurrentRow(0);
        button(&controller.window_, QStringLiteral("恢复所选应用"))->click();
        QVERIFY(!controller.hidden_.isEmpty());
        controller.saveSettingsDraft(false);
        QVERIFY(controller.hidden_.isEmpty());
        QVERIFY(controller.settings_.value("hidden/executables").toStringList().isEmpty());
        controller.window_.hide();
        controller.anchor(snapshot());
        controller.menu();
        button(controller.menu_, QStringLiteral("更多"))->click();
        button(controller.menu_, QStringLiteral("更多设置"))->click();
        QVERIFY(controller.window_.isVisible());
        QVERIFY(!controller.menu_ && !controller.anchor_ && !controller.result_);
        QVERIFY(requests_.isEmpty());
    }
    void resultSurvivesOutsideClicksAndCanBeRestored()
    {
        Controller controller(false);
        controller.anchor(snapshot());
        controller.generate(QStringLiteral("翻译"));
        QTRY_VERIFY(controller.result_->findChild<QPushButton *>("copyResult")->isEnabled());
        auto *panel = controller.result_.data();
        QCOMPARE(panel->windowType(), Qt::Window);
        QVERIFY(!panel->parentWidget());
        controller.generation_ = "synthetic-agent";
        for (const auto &type : {"OutsideClick", "TargetInvalidated", "Candidate", "SelectionRejected"}) {
            controller.message(envelope(type, controller.generation_, {{"session_generation", controller.session_},
                {"candidate_id", "synthetic-candidate"}, {"error", "SELECT_UNAVAILABLE"}}));
            QCOMPARE(controller.result_.data(), panel);
        }
        panel->hide();
        panel->move(-10000, -10000);
        controller.showSettings();
        controller.window_.findChild<QPushButton *>("restoreResult")->click();
        QVERIFY(panel->isVisible());
        QCOMPARE(controller.window_.windowType(), Qt::Window);
        QVERIFY(!controller.window_.windowIcon().isNull());
        controller.window_.hide();
        QVERIFY(panel->isVisible());
        QVERIFY(QGuiApplication::screenAt(panel->frameGeometry().center()));
        QCOMPARE(panel->findChild<QPlainTextEdit *>("modelOutput")->toPlainText(), QStringLiteral("Synthetic answer 1"));
        panel->showMinimized();
        controller.restoreResult();
        QVERIFY(!panel->isMinimized());
        controller.message(envelope("SessionUnavailable", controller.generation_, {{"session_generation", controller.session_}}));
        QVERIFY(!controller.result_ && controller.snapshot_.isEmpty());
        controller.restoreResult();
        QVERIFY(controller.status_->text().contains(QStringLiteral("没有可恢复")));
    }
};
}
int main(int argc, char **argv)
{
    if (qEnvironmentVariable("AI_SELECTION_SYNTHETIC_SESSION") != "1") return 77;
    if (argc == 2 && QByteArray(argv[1]) == "--synthetic-stalled-keyring") {
        QCoreApplication application(argc, argv);
        Selection::StalledKeyring keyring;
        auto bus = QDBusConnection::sessionBus();
        if (!bus.registerVirtualObject("/org/freedesktop/secrets", &keyring, QDBusConnection::SubPath)
            || !bus.registerService("org.freedesktop.secrets")) return 1;
        return application.exec();
    }
    Selection::configureHighDpi();
    Dtk::Widget::DApplication application(argc, argv);
    Selection::ScopeTests tests;
    return QTest::qExec(&tests, argc, argv);
}
#include "scope_controller_tests.moc"
