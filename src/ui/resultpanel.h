#pragma once
#include "domain/featurepreferences.h"
#include <DMainWindow>

class QComboBox;
class QHBoxLayout;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QTimer;
namespace Selection {
class ResultPanel : public Dtk::Widget::DMainWindow {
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
    void showEvent(QShowEvent *event) override;
    bool eventFilter(QObject *object, QEvent *event) override;
private:
    void submit();
    void chooseTask();
    void updateTaskControls();
    void fitContent();
    void updateResponsiveLayout();
    void updateTheme();
    void fitText(QPlainTextEdit *editor, int minimumHeight, int maximumHeight = 0);
    QWidget *content_ = nullptr;
    QWidget *translationParameters_ = nullptr;
    QLabel *heading_ = nullptr;
    QComboBox *skill_ = nullptr;
    QComboBox *source_ = nullptr;
    QComboBox *target_ = nullptr;
    QComboBox *tone_ = nullptr;
    QLabel *status_ = nullptr;
    QLabel *compatibilityNotice_ = nullptr;
    QPlainTextEdit *output_ = nullptr;
    QPlainTextEdit *history_ = nullptr;
    QPlainTextEdit *question_ = nullptr;
    QWidget *composer_ = nullptr;
    QWidget *actions_ = nullptr;
    QHBoxLayout *actionsLayout_ = nullptr;
    QHBoxLayout *suggestionsLayout_ = nullptr;
    QPushButton *followup_ = nullptr;
    QPushButton *send_ = nullptr;
    QPushButton *copy_ = nullptr;
    QPushButton *regenerate_ = nullptr;
    QPushButton *stop_ = nullptr;
    QPushButton *writeback_ = nullptr;
    bool writebackAvailable_ = false;
    bool writebackPending_ = false;
    bool busy_ = false;
    bool awaitingQuestion_ = false;
    bool updatingTheme_ = false;
    QTimer *fitTextTimer_ = nullptr;
    QString completedText_;
};
}
