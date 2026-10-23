#include "app/controller.h"
#include "ui/applicationinit.h"
#include <DApplication>
#include <QtTest>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>

using namespace Selection;
class SettingsFeedbackTests : public QObject {
    Q_OBJECT
private slots:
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
        QCOMPARE(input->echoMode(), QLineEdit::Normal);
        QVERIFY(window->findChild<QScrollArea *>());
        QTest::qWait(30);
        test->click();
        QVERIFY(status->text().contains(QStringLiteral("请先填写并保存")));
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
    Selection::configureHighDpi();
    Dtk::Widget::DApplication application(argc, argv);
    Log::setLevel(Log::Level::Debug);
    SettingsFeedbackTests tests;
    return QTest::qExec(&tests, argc, argv);
}
#include "settings_feedback_tests.moc"
