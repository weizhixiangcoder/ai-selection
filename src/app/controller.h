#pragma once
#include "ipc/channel.h"
#include "ai/ollamaprovider.h"
#include "ai/openaiprovider.h"
#include "credentials.h"
#include "diagnostics/logging.h"
#include <QProcess>
#include <QJsonObject>
#include <QSettings>
#include <QTimer>
#include <DMainWindow>
#include <QPointer>

class QCheckBox;
class QLineEdit;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QListWidget;
class QComboBox;
namespace Selection {
class Controller : public QObject {
    Q_OBJECT
public:
    explicit Controller(bool diagnosticOnly, QObject *parent = nullptr);
    ~Controller() override;
    void showSettings();
    void setLogLevel(Log::Level level);
private:
    void startAgent();
    void message(const QJsonObject &message);
    void updatePolicy();
    void dismiss(bool cancelCapture = true);
    void anchor(const QJsonObject &snapshot);
    void menu();
    void generate(const QString &skill);
    void save();
    void applySettings();
    void hideSource();
    bool eventFilter(QObject *object, QEvent *event) override;
    QSettings settings_;
    Dtk::Widget::DMainWindow window_;
    QCheckBox *enabled_ = nullptr;
    QLineEdit *endpoint_ = nullptr;
    QLineEdit *model_ = nullptr;
    QComboBox *mode_ = nullptr;
    QLineEdit *cloudEndpoint_ = nullptr;
    QLineEdit *cloudModel_ = nullptr;
    QLineEdit *keyInput_ = nullptr;
    QLabel *keyStatus_ = nullptr;
    QLabel *modelStatus_ = nullptr;
    QPushButton *save_ = nullptr;
    QPushButton *test_ = nullptr;
    Credentials credentials_;
    QString cloudKey_;
    QString pendingKey_;
    QJsonObject pendingConfiguration_;
    bool clearingKey_ = false;
    QLabel *status_ = nullptr;
    QListWidget *hiddenList_ = nullptr;
    QProcess agent_;
    Channel *channel_ = nullptr;
    OllamaProvider provider_;
    OpenAIProvider cloud_;
    OpenAIProvider connectionTest_;
    QPointer<QWidget> anchor_;
    QPointer<QWidget> menu_;
    QPointer<QWidget> result_;
    QPlainTextEdit *output_ = nullptr;
    QLabel *resultStatus_ = nullptr;
    QPushButton *copy_ = nullptr;
    QJsonObject snapshot_;
    QString generation_;
    QString session_;
    QString pendingCandidate_;
    QStringList hidden_;
    QString plainText_;
    QString question_;
    bool diagnosticOnly_ = false;
    bool stopping_ = false;
    QTimer handshake_;
    QTimer recovery_;
};
}
