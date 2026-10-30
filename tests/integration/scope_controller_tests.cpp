#include "app/controller.h"
#include "ui/applicationinit.h"
#include "ui/featuresettings.h"
#include <DApplication>
#include <QCheckBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLabel>
#include <QMessageBox>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScopeGuard>
#include <QTcpServer>
#include <QTcpSocket>
#include <QtTest>
#include <memory>
#include <sys/socket.h>

namespace Selection {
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
    void uosExperimentBlocksModelAndWriteback()
    {
        Controller controller(false, nullptr, "x11", true);
        controller.preferences_.primaryCompatibility = true;
        controller.preferences_.primaryCompatibilityAcknowledged = true;
        controller.anchor(snapshot());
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
    void fcitxConfirmationOneShotAndInvalidation()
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
        controller.result_->finish("synthetic-result", "done");
        int confirmations = 0;
        QTimer response;
        connect(&response, &QTimer::timeout, this, [&] {
            auto *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            if (!dialog) return;
            QCOMPARE(dialog->defaultButton(), dialog->button(QMessageBox::No));
            ++confirmations;
            dialog->button(confirmations == 1 ? QMessageBox::No : QMessageBox::Yes)->click();
        });
        response.start(10);
        controller.writeback("synthetic-result");
        QVERIFY(controller.writeTransaction_.isEmpty());
        controller.writeback("synthetic-result");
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
        QCOMPARE(confirmations, 2);
        controller.message(envelope("FcitxOutcome", controller.generation_, {{"transaction_id", transaction}, {"code", "COMMIT_SENT"}}));
        QVERIFY(!controller.fcitxAvailable_ && controller.writeTransaction_.isEmpty());
        QVERIFY(controller.result_->findChild<QLabel *>("resultStatus")->text().contains(QStringLiteral("不代表编辑成功确认")));
        controller.writeback("must-not-repeat");
        QCOMPARE(confirmations, 2);
        response.stop();
        controller.fcitxAvailable_ = true;
        QTimer invalidate;
        connect(&invalidate, &QTimer::timeout, this, [&] {
            auto *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            if (!dialog) return;
            invalidate.stop();
            controller.fcitxAvailable_ = false;
            dialog->done(QMessageBox::Yes);
        });
        invalidate.start(10);
        controller.writeback("must-not-submit");
        QVERIFY(controller.writeTransaction_.isEmpty());
    }
    void compatibilityConsentPersistsAndCanBeRevoked()
    {
        Controller controller(false);
        auto selection = snapshot();
        selection.insert("selection_id", "synthetic-compatibility");
        selection.insert("capture_method", "primary-compat");
        selection.insert("privacy_verified", false);
        controller.anchor(selection);
        int confirmations = 0;
        bool defaultNo = false;
        QTimer response;
        connect(&response, &QTimer::timeout, this, [&] {
            auto *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            if (!dialog) return;
            ++confirmations;
            defaultNo = dialog->defaultButton() == dialog->button(QMessageBox::No);
            dialog->button(confirmations == 1 ? QMessageBox::No : QMessageBox::Yes)->click();
        });
        response.start(10);
        controller.generate("解释");
        QCOMPARE(confirmations, 1);
        QVERIFY(defaultNo && requests_.isEmpty() && !controller.preferences_.primaryCompatibilityAcknowledged);
        QVERIFY(!controller.settings_.value("capture/primaryCompatibilityAcknowledged", false).toBool());
        controller.request("解释");
        QTRY_COMPARE(requests_.size(), 1);
        QTRY_VERIFY(!controller.conversation_.active());
        QVERIFY(controller.preferences_.primaryCompatibilityAcknowledged);
        QVERIFY(controller.settings_.value("capture/primaryCompatibilityAcknowledged").toBool());
        QVERIFY(controller.window_.findChild<QCheckBox *>("primaryCompatibilityAcknowledged")->isChecked());
        QVERIFY(!controller.result_->findChild<QLabel *>("compatibilityNotice")->isHidden());
        controller.request("问 AI", "Synthetic followup");
        QTRY_COMPARE(requests_.size(), 2);
        QTRY_VERIFY(!controller.conversation_.active());
        QCOMPARE(confirmations, 2);
        selection.insert("selection_id", "synthetic-compatibility-new-selection");
        controller.anchor(selection);
        QVERIFY(controller.preferences_.primaryCompatibilityAcknowledged);
        controller.generate("解释");
        QTRY_COMPARE(requests_.size(), 3);
        QTRY_VERIFY(!controller.conversation_.active());
        QCOMPARE(confirmations, 2);
        controller.dismiss();
        Controller restarted(false);
        QVERIFY(restarted.preferences_.primaryCompatibilityAcknowledged);
        restarted.anchor(selection);
        restarted.generate("解释");
        QTRY_COMPARE(requests_.size(), 4);
        QTRY_VERIFY(!restarted.conversation_.active());
        QCOMPARE(confirmations, 2);
        restarted.window_.findChild<QCheckBox *>("primaryCompatibilityAcknowledged")->setChecked(false);
        restarted.window_.findChild<QPushButton *>("saveFeatureSettings")->click();
        QVERIFY(!restarted.preferences_.primaryCompatibilityAcknowledged);
        QVERIFY(!restarted.settings_.value("capture/primaryCompatibilityAcknowledged").toBool());
        restarted.anchor(selection);
        restarted.generate("解释");
        QTRY_COMPARE(requests_.size(), 5);
        QTRY_VERIFY(!restarted.conversation_.active());
        QCOMPARE(confirmations, 3);
        response.stop();
    }
    void compatibilityModalInvalidationAndStrictMode()
    {
        Controller controller(false);
        auto selection = snapshot();
        selection.insert("capture_method", "primary-compat");
        controller.anchor(selection);
        bool invalidated = false;
        QTimer response;
        connect(&response, &QTimer::timeout, this, [&] {
            auto *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            if (!dialog) return;
            response.stop();
            invalidated = true;
            controller.dismiss();
            dialog->done(QMessageBox::Yes);
        });
        response.start(10);
        controller.generate("解释");
        QVERIFY(invalidated && requests_.isEmpty() && !controller.preferences_.primaryCompatibilityAcknowledged);
        QVERIFY(!controller.settings_.value("capture/primaryCompatibilityAcknowledged", false).toBool());
        controller.preferences_.primaryCompatibility = false;
        controller.anchor(selection);
        controller.generate("解释");
        QVERIFY(requests_.isEmpty() && !controller.preferences_.primaryCompatibilityAcknowledged);
        QVERIFY(controller.result_->findChild<QLabel *>("resultStatus")->text().contains(QStringLiteral("兼容取词已关闭")));
    }
    void compatibilityConfirmationDoesNotOverrideSensitivePolicy()
    {
        Controller controller(false);
        controller.preferences_.blockSensitive = true;
        auto selection = snapshot("sk-12345678901234567890");
        selection.insert("capture_method", "primary-compat");
        selection.insert("privacy", "LocalOnly");
        controller.anchor(selection);
        QTimer response;
        connect(&response, &QTimer::timeout, this, [&] {
            auto *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            if (dialog) dialog->button(QMessageBox::Yes)->click();
        });
        response.start(10);
        controller.generate("解释");
        response.stop();
        QVERIFY(controller.preferences_.primaryCompatibilityAcknowledged && requests_.isEmpty());
        QVERIFY(!controller.conversation_.active());
        QVERIFY(controller.result_->findChild<QLabel *>("resultStatus")->text().contains(QStringLiteral("隐私设置禁止")));
    }
    void compatibilityConsentSaveFailureDoesNotSend()
    {
        Controller controller(false);
        const auto filename = controller.settings_.fileName();
        QVERIFY(!controller.preferences_.primaryCompatibilityAcknowledged);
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
        QTimer accept;
        int confirmations = 0;
        connect(&accept, &QTimer::timeout, this, [&] {
            if (auto *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                ++confirmations;
                dialog->button(QMessageBox::Yes)->click();
            }
        });
        accept.start(10);
        controller.generate("解释");
        QCOMPARE(confirmations, 1);
        QVERIFY2(controller.settings_.status() == QSettings::AccessError,
            qPrintable(controller.result_->findChild<QLabel *>("resultStatus")->text()));
        QVERIFY(requests_.isEmpty() && !controller.preferences_.primaryCompatibilityAcknowledged);
        QVERIFY(!controller.window_.findChild<QCheckBox *>("primaryCompatibilityAcknowledged")->isChecked());
        QVERIFY(controller.result_->findChild<QLabel *>("resultStatus")->text().contains(QStringLiteral("无法保存兼容取词确认")));
    }
    void rememberedConsentDoesNotOverridePrivacy_data()
    {
        QTest::addColumn<bool>("cloudBlocked");
        QTest::newRow("cloud-uploads-disabled") << true;
        QTest::newRow("strict-sensitive-local") << false;
    }
    void rememberedConsentDoesNotOverridePrivacy()
    {
        QFETCH(bool, cloudBlocked);
        Controller controller(false);
        controller.preferences_.primaryCompatibilityAcknowledged = true;
        controller.preferences_.cloudUploads = !cloudBlocked;
        controller.preferences_.blockSensitive = !cloudBlocked;
        controller.settings_.setValue("ai/mode", cloudBlocked ? "cloud" : "local");
        auto selection = snapshot();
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
    void optionalCloudConfirmationCancelsWithoutRequest()
    {
        Controller controller(false);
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
        controller.anchor(snapshot());
        reject.start(0);
        controller.generate("解释");
        reject.stop();
        QVERIFY(answered);
        QVERIFY(!controller.conversation_.active());
        QVERIFY(requests_.isEmpty());
        QVERIFY(controller.result_->findChild<QLabel *>("resultStatus")->text().contains(QStringLiteral("未发送请求")));
    }
    void featureSettingsSaveAndPrivacyGates()
    {
        Controller controller(false);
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
        QCOMPARE(controller.result_->findChild<QLabel *>("resultTitle")->text(), QStringLiteral("问 AI"));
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
        QVERIFY(QGuiApplication::screenAt(panel->frameGeometry().center()));
        QCOMPARE(panel->findChild<QPlainTextEdit *>("modelOutput")->toPlainText(), QStringLiteral("Synthetic answer 1"));
        panel->showMinimized();
        controller.restoreResult();
        QVERIFY(!panel->isMinimized());
        controller.message(envelope("SessionLocked", controller.generation_, {{"session_generation", controller.session_}}));
        QVERIFY(!controller.result_ && controller.snapshot_.isEmpty());
        controller.restoreResult();
        QVERIFY(controller.status_->text().contains(QStringLiteral("没有可恢复")));
    }
};
}
int main(int argc, char **argv)
{
    if (qEnvironmentVariable("AI_SELECTION_SYNTHETIC_SESSION") != "1") return 77;
    Selection::configureHighDpi();
    Dtk::Widget::DApplication application(argc, argv);
    Selection::ScopeTests tests;
    return QTest::qExec(&tests, argc, argv);
}
#include "scope_controller_tests.moc"
