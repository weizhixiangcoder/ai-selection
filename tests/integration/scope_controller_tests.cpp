#include "app/controller.h"
#include "ui/applicationinit.h"
#include "ui/featuresettings.h"
#include <DApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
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
#include <QTcpServer>
#include <QTcpSocket>
#include <QtTest>
#include <memory>
#include <sys/socket.h>
#include <unistd.h>
#include <cstdio>
#include <xcb/xcb.h>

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
        for (const auto &event : {"SelectionRejected", "TargetInvalidated", "OutsideClick", "SessionLocked",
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
    void readOnlyWritebackRejectedWithoutConfirmation_data()
    {
        QTest::addColumn<bool>("writer");
        QTest::newRow("ordinary-read-only") << false;
        QTest::newRow("wps-read-only") << true;
    }
    void readOnlyWritebackRejectedWithoutConfirmation()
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
                dialog->button(QMessageBox::Yes)->click();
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
        QTimer response;
        connect(&response, &QTimer::timeout, this, [&] {
            if (auto *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
                dialog->button(QMessageBox::Yes)->click();
        });
        response.start(10);
        QTest::mouseClick(button, Qt::LeftButton);
        response.stop();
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
        QTimer response;
        connect(&response, &QTimer::timeout, this, [&] {
            if (auto *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
                dialog->button(QMessageBox::Yes)->click();
        });
        response.start(10);
        QTest::mouseClick(button, Qt::LeftButton);
        response.stop();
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
        QTimer response;
        connect(&response, &QTimer::timeout, this, [&] {
            if (auto *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
                dialog->button(QMessageBox::Yes)->click();
        });
        response.start(10);
        QTest::mouseClick(button, Qt::LeftButton);
        response.stop();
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
        for (const auto &action : {"confirm", "cancel", "invalidate", "external-focus"})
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
        QTimer response;
        connect(&response, &QTimer::timeout, this, [&] {
            if (auto *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                response.stop();
                dialog->activateWindow();
                QVERIFY(QTest::qWaitForWindowActive(dialog));
                QTRY_COMPARE(activeWindow(), xcb_window_t(dialog->winId()));
                QCOMPARE(dialog->defaultButton(), dialog->button(QMessageBox::No));
                if (action == "external-focus") {
                    xcb_map_window(connection, otherId);
                    xcb_flush(connection);
                    QCOMPARE(QProcess::execute("xdotool", {"windowactivate", "--sync", QString::number(otherId)}), 0);
                    QTRY_COMPARE(activeWindow(), otherId);
                }
                if (action == "invalidate") controller.fcitxAvailable_ = false;
                auto *answer = dialog->button(action == "cancel" ? QMessageBox::No : QMessageBox::Yes);
                answer->click();
            }
        });
        response.start(10);
        controller.writeback("synthetic-result");
        response.stop();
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
        } else {
            QTest::qWait(100);
            QVERIFY(activeWindow() != hostId);
            QVERIFY(controller.writeTransaction_.isEmpty());
            QVERIFY(controller.result_->isVisible());
        }
        if (action == "cancel" || action == "invalidate")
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
        QTimer response;
        connect(&response, &QTimer::timeout, this, [&] {
            if (auto *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                QCOMPARE(dialog->defaultButton(), dialog->button(QMessageBox::No));
                dialog->button(QMessageBox::Yes)->click();
            }
        });
        response.start(10);
        QTest::mouseClick(button, Qt::LeftButton);
        response.stop();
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
    void compatibilityConsentPersistsAndCanBeRevoked_data()
    {
        QTest::addColumn<bool>("writer");
        QTest::newRow("ordinary") << false;
        QTest::newRow("wps-writer") << true;
    }
    void compatibilityConsentPersistsAndCanBeRevoked()
    {
        QFETCH(bool, writer);
        Controller controller(false);
        controller.showSettings(Controller::SettingsPage::Privacy);
        QTRY_VERIFY(controller.window_.findChild<QCheckBox *>("primaryCompatibilityAcknowledged"));
        auto selection = writer ? wpsSnapshot() : snapshot();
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
        const auto followup = requests_.last().value("messages").toArray();
        QCOMPARE(followup.at(3).toObject().value("content").toString(), QString("Synthetic answer 1"));
        QVERIFY(followup.last().toObject().value("content").toString().contains("Synthetic followup"));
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
        restarted.showSettings();
        restarted.window_.findChild<QListWidget *>("settingsNavigation")->setCurrentRow(4);
        QTRY_VERIFY(restarted.window_.findChild<QCheckBox *>("primaryCompatibilityAcknowledged"));
        restarted.window_.findChild<QCheckBox *>("primaryCompatibilityAcknowledged")->setChecked(false);
        restarted.window_.findChild<QPushButton *>("saveFeatureSettings")->click();
        QVERIFY(!restarted.preferences_.primaryCompatibilityAcknowledged);
        QVERIFY(!restarted.settings_.value("capture/primaryCompatibilityAcknowledged").toBool());
        restarted.anchor(selection);
        restarted.generate("解释");
        QTRY_COMPARE(requests_.size(), 5);
        QTRY_VERIFY(!restarted.conversation_.active());
        QCOMPARE(confirmations, 3);
        restarted.preferences_.primaryCompatibility = false;
        restarted.anchor(selection);
        restarted.generate("解释");
        QCOMPARE(requests_.size(), 5);
        QCOMPARE(confirmations, 3);
        QVERIFY(restarted.result_->findChild<QLabel *>("resultStatus")->text().contains(QStringLiteral("兼容取词已关闭")));
        response.stop();
    }
    void compatibilityModalInvalidationAndStrictMode_data()
    {
        QTest::addColumn<bool>("writer");
        QTest::newRow("ordinary") << false;
        QTest::newRow("wps-writer") << true;
    }
    void compatibilityModalInvalidationAndStrictMode()
    {
        QFETCH(bool, writer);
        Controller controller(false);
        auto selection = writer ? wpsSnapshot() : snapshot();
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
        controller.showSettings(Controller::SettingsPage::Privacy);
        QTRY_VERIFY(controller.window_.findChild<QCheckBox *>("primaryCompatibilityAcknowledged"));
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
        QTest::addColumn<bool>("writer");
        QTest::newRow("cloud-uploads-disabled") << true << false;
        QTest::newRow("strict-sensitive-local") << false << false;
        QTest::newRow("wps-cloud-uploads-disabled") << true << true;
        QTest::newRow("wps-strict-sensitive-local") << false << true;
    }
    void rememberedConsentDoesNotOverridePrivacy()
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
    void wpsRememberedConsentDoesNotOverrideCloudSensitivity_data()
    {
        QTest::addColumn<QString>("sensitive");
        QTest::newRow("local-only-privacy") << QString("privacy");
        QTest::newRow("sensitive-selection") << QString("selection");
        QTest::newRow("sensitive-question") << QString("question");
    }
    void wpsRememberedConsentDoesNotOverrideCloudSensitivity()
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
