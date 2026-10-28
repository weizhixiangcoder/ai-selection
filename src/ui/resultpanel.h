#pragma once
#include <QWidget>

class QLabel;
class QPlainTextEdit;
class QPushButton;
namespace Selection {
class ResultPanel : public QWidget {
    Q_OBJECT
public:
    ResultPanel(const QString &skill, const QString &selection);
    void showQuestion();
    void begin(const QString &history, const QString &status, const QString &skill = {});
    void updateText(const QString &text);
    void finish(const QString &text, const QString &status);
    void fail(const QString &status, bool canRegenerate);
    void setWritebackAvailable(bool available);
    void setWritebackPending(bool pending);
    void writebackFinished(const QString &status);
    void setCompatibilityNotice(bool visible);
signals:
    void questionRequested(const QString &question);
    void regenerateRequested();
    void stopRequested();
    void settingsRequested();
    void dismissRequested();
    void writebackRequested(const QString &text);
protected:
    bool eventFilter(QObject *object, QEvent *event) override;
private:
    void submit();
    QLabel *title_ = nullptr;
    QLabel *status_ = nullptr;
    QLabel *compatibilityNotice_ = nullptr;
    QPlainTextEdit *output_ = nullptr;
    QPlainTextEdit *history_ = nullptr;
    QPlainTextEdit *question_ = nullptr;
    QWidget *composer_ = nullptr;
    QPushButton *send_ = nullptr;
    QPushButton *copy_ = nullptr;
    QPushButton *regenerate_ = nullptr;
    QPushButton *stop_ = nullptr;
    QPushButton *writeback_ = nullptr;
    bool writebackAvailable_ = false;
    bool writebackPending_ = false;
    bool busy_ = false;
    QString completedText_;
};
}
