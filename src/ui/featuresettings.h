#pragma once
#include "domain/featurepreferences.h"
#include <QWidget>

class QListWidget;
class QComboBox;
class QPlainTextEdit;
class QCheckBox;
class QLabel;
namespace Selection {
class FeatureSettings final : public QWidget {
    Q_OBJECT
public:
    explicit FeatureSettings(const FeaturePreferences &preferences, QWidget *parent = nullptr);
    FeaturePreferences preferences();
    void setPreferences(const FeaturePreferences &preferences);
    void showFeedback(const QString &text);
    void setCompatibilityAcknowledged(bool acknowledged);
signals:
    void saveRequested();
private:
    void updateMoreState();
    void updatePrompt();
    void storeTemplate();
    QListWidget *defaults_ = nullptr;
    QListWidget *more_ = nullptr;
    QComboBox *skill_ = nullptr;
    QComboBox *target_ = nullptr;
    QComboBox *tone_ = nullptr;
    QPlainTextEdit *prompt_ = nullptr;
    QCheckBox *uploads_ = nullptr;
    QCheckBox *confirmation_ = nullptr;
    QCheckBox *sensitive_ = nullptr;
    QCheckBox *primaryCompatibility_ = nullptr;
    QCheckBox *primaryCompatibilityAcknowledged_ = nullptr;
    FeaturePreferences value_;
    QString editingSkill_;
    QLabel *feedback_ = nullptr;
};
}
