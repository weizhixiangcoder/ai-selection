#pragma once
#include "domain/featurepreferences.h"
#include <QWidget>

class QComboBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;
namespace Selection {
class ResultPanel : public QWidget {
    Q_OBJECT
public:
    ResultPanel(const QString &skill, const QString &selection, const FeaturePreferences &preferences = {});
    QString skill() const;
    QString translationTarget() const;
    QString polishTone() const;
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
    void taskRequested(const QString &skill);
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
    void chooseTask();
    void updateTaskControls();
    void fitContent();
    QWidget *content_ = nullptr;
    QComboBox *skill_ = nullptr;
    QComboBox *target_ = nullptr;
    QComboBox *tone_ = nullptr;
    QLabel *status_ = nullptr;
    QLabel *compatibilityNotice_ = nullptr;
    QPlainTextEdit *output_ = nullptr;
    QPlainTextEdit *history_ = nullptr;
    QPlainTextEdit *question_ = nullptr;
    QWidget *composer_ = nullptr;
    QWidget *actions_ = nullptr;
    QPushButton *send_ = nullptr;
    QPushButton *copy_ = nullptr;
    QPushButton *regenerate_ = nullptr;
    QPushButton *stop_ = nullptr;
    QPushButton *writeback_ = nullptr;
    bool writebackAvailable_ = false;
    bool writebackPending_ = false;
    bool busy_ = false;
    bool awaitingQuestion_ = false;
    QString completedText_;
};
}
