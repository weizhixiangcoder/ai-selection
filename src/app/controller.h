#pragma once
#include "ipc/channel.h"
#include "ai/ollamaprovider.h"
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
namespace Selection {
class Controller : public QObject {
    Q_OBJECT
public:
    explicit Controller(bool diagnosticOnly, QObject *parent = nullptr);
    ~Controller() override;
    void showSettings();
private:
    void startAgent();
    void message(const QJsonObject &message);
    void updatePolicy();
    void dismiss(bool cancelCapture = true);
    void anchor(const QJsonObject &snapshot);
    void menu();
    void generate(const QString &skill);
    void save();
    void hideSource();
    bool eventFilter(QObject *object, QEvent *event) override;
    QSettings settings_;
    Dtk::Widget::DMainWindow window_;
    QCheckBox *enabled_ = nullptr;
    QLineEdit *endpoint_ = nullptr;
    QLineEdit *model_ = nullptr;
    QLabel *status_ = nullptr;
    QListWidget *hiddenList_ = nullptr;
    QProcess agent_;
    Channel *channel_ = nullptr;
    OllamaProvider provider_;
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
};
}
