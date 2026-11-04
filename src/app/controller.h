#pragma once
#include "ipc/channel.h"
#include "ai/ollamaprovider.h"
#include "ai/openaiprovider.h"
#include "ai/conversation.h"
#include "credentials.h"
#include "diagnostics/logging.h"
#include "ui/selectionmenu.h"
#include "ui/resultpanel.h"
#include "domain/featurepreferences.h"
#include <QProcess>
#include <QJsonObject>
#include <QSettings>
#include <QTimer>
#include <DMainWindow>
#include <QPointer>
#include <QElapsedTimer>

class QCheckBox;
class QLineEdit;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QListWidget;
class QComboBox;
class QVBoxLayout;
namespace Selection {
class FeatureSettings;
class Controller : public QObject {
    Q_OBJECT
public:
    enum class SettingsPage { Overview = 0, WakeCompatibility = 1, Skills = 2, Model = 3, Privacy = 4 };
    explicit Controller(bool diagnosticOnly, QObject *parent = nullptr, const QString &selectionBackend = "x11", bool uosCompatibilityExperiment = false);
    ~Controller() override;
    void showSettings(SettingsPage page = SettingsPage::Overview);
    void setLogLevel(Log::Level level);
    void ensureAgent();
private:
    friend class ScopeTests;
    FeatureSettings *ensureFeatureSettings();
    void startSkillsPageTiming();
    void startAgent();
    void scheduleAgentRestart();
    void message(const QJsonObject &message);
    void updatePolicy();
    void dismiss(bool cancelCapture = true);
    void anchor(const QJsonObject &snapshot);
    void menu();
    void generate(const QString &skill);
    void request(const QString &skill, const QString &question = {}, bool regenerate = false);
    bool save();
    QString cloudPhaseLabel(const QString &phase) const;
    QString cloudFailureHint(const QString &code) const;
    void applySettings();
    void resetSettingsDraft();
    void hideApiKey();
    void saveSettingsDraft(bool closeAfterSave);
    void hideSource();
    void addHiddenApplication(const QString &executable);
    void syncInternalWindows();
    void restoreResult();
    void writeback(const QString &text);
    void finishWriteback(const QString &status);
    void agentUnavailable();
    bool eventFilter(QObject *object, QEvent *event) override;
    QSettings settings_;
    FeaturePreferences preferences_;
    Dtk::Widget::DMainWindow window_;
    QListWidget *settingsNavigation_ = nullptr;
    QVBoxLayout *skillsLayout_ = nullptr;
    QVBoxLayout *privacyLayout_ = nullptr;
    QPointer<FeatureSettings> featureSettings_;
    QPointer<QWidget> skillsPlaceholder_;
    QTimer skillsPrewarm_;
    quint64 skillsPageRevision_ = 0;
    QElapsedTimer skillsPageTimer_;
    bool skillsPageSelected_ = false;
    bool skillsPagePainted_ = false;
    bool skillsPageReady_ = false;
    QCheckBox *enabled_ = nullptr;
    QCheckBox *fcitxWriteback_ = nullptr;
    QLineEdit *endpoint_ = nullptr;
    QLineEdit *model_ = nullptr;
    QComboBox *mode_ = nullptr;
    QLineEdit *cloudEndpoint_ = nullptr;
    QLineEdit *cloudModel_ = nullptr;
    QLineEdit *keyInput_ = nullptr;
    QPushButton *keyVisibility_ = nullptr;
    bool savedKeyPreview_ = false;
    QLabel *keyStatus_ = nullptr;
    QLabel *modelStatus_ = nullptr;
    QLabel *settingsFeedback_ = nullptr;
    QPushButton *save_ = nullptr;
    QPushButton *test_ = nullptr;
    QString cloudTestPhase_;
    int cloudTestHttpStatus_ = 0;
    int cloudTestNetworkError_ = 0;
    qint64 cloudTestElapsedMs_ = 0;
    Credentials credentials_;
    QString cloudKey_;
    bool credentialsPending_ = false;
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
    QPointer<SelectionMenu> menu_;
    QPointer<ResultPanel> result_;
    QJsonObject snapshot_;
    QString generation_;
    QString session_;
    QString pendingCandidate_;
    QString pendingCaptureRoute_;
    QStringList hidden_;
    Conversation conversation_;
    QString effectiveSelection_;
    bool selectionConfirmed_ = false;
    bool fcitxAvailable_ = false;
    bool fcitxCompatibility_ = false;
    bool writebackCapabilityClosed_ = false;
    bool writebackTerminal_ = false;
    bool writeDispatched_ = false;
    QString writeTransaction_;
    QString pendingWriteText_;
    QString pendingWriteSelection_;
    QString pendingWriteSession_;
    QTimer writeTimeout_;
    QTimer writeDispatch_;
    bool diagnosticOnly_ = false;
    bool uosCompatibilityExperiment_ = false;
    QString selectionBackend_ = "x11";
    bool stopping_ = false;
    bool agentUnavailableHandled_ = false;
    bool closeAfterSave_ = false;
    bool applyingDraft_ = false;
    bool saveSucceeded_ = false;
    bool credentialChangedForSave_ = false;
    bool captureEnabled_ = false;
    bool writebackEnabled_ = true;
    QCheckBox *autostart_ = nullptr;
    QComboBox *language_ = nullptr;
    FeaturePreferences pendingPreferences_;
    QTimer handshake_;
    QTimer recovery_;
    QTimer agentRestart_;
    QElapsedTimer agentRestartWindow_;
    int agentRestartAttempts_ = 0;
};
}
