#pragma once
#include "ipc/channel.h"
#include "accessibility.h"
#include "primaryselection.h"
#include "x11gesture.h"
#include "fcitxwriter.h"
#include "x11selectionsource.h"
#include <QTimer>
#include <QSet>
#include <xcb/xcb.h>
#include <memory>

namespace Selection {
class Agent : public QObject {
    Q_OBJECT
public:
    Agent(qintptr descriptor, bool diagnosticOnly, const QString &selectionBackend = "x11", QObject *parent = nullptr, bool uosCompatibilityExperiment = false);
    ~Agent() override;
private slots:
    void keyPress(const QString &key, int horizontal, int vertical, const QString &area);
    void buttonPress(int button, int horizontal, int vertical, const QString &area);
    void buttonRelease(int button, int horizontal, int vertical, const QString &area);
    void x11ButtonPress(int button, int horizontal, int vertical, quint32 timestamp, qint64 observedAt);
    void x11ButtonRelease(int button, int horizontal, int vertical, quint32 timestamp, qint64 observedAt);
    void lockedChanged(bool locked);
private:
    friend class AgentWakeTests;
    void wakePrimary();
    void policy(const QJsonObject &message);
    void registerMonitor();
    void unregisterMonitor();
    void send(const QString &type, const QJsonObject &payload = {});
    void initializeDesktopGuards();
    void queryLockState();
    void invalidate(const QString &reason);
    void drainXEvents();
    void finishSelection(const QJsonObject &result);
    void requestPrimary(const QString &candidate, bool privacyVerified, bool readOnly = false);
    void beginSelection(int button, int horizontal, int vertical, const QString &area, bool fromDde, quint32 timestamp = 0, qint64 observedAt = 0);
    void endSelection(int button, int horizontal, int vertical, const QString &area, bool fromDde, qint64 observedAt = 0);
    void rejectSelection(const QString &code);
    void captureWriteTarget(const QJsonObject &snapshot);
    void commitFcitx(const QJsonObject &payload);
    void pollFcitx();
    void scheduleFcitxPoll(const QString &transaction);
    void traceFcitxFocus(const QString &stage);
    void finishFcitx(const QString &status);
    void cancelFcitx();
    bool writeSourceAlive() const;
    bool readSourceCurrent() const;
    bool primaryFirst() const;
    quint32 property(quint32 window, quint32 atom) const;
    bool pointerIsOurs() const;
    bool windowIsOurs(quint32 window) const;
    using Foreground = X11SourceIdentity;
    Foreground foreground() const;
    Channel channel_;
    Accessibility accessibility_;
    std::unique_ptr<X11GestureSource> x11Gesture_;
    std::unique_ptr<PrimarySelection> primarySelection_;
    std::unique_ptr<X11SelectionSource> selectionSource_;
    QTimer primaryTimeout_;
    QString generation_;
    QString monitorService_;
    QString monitorPath_;
    QString area_;
    QString candidate_;
    QString session_;
    Foreground pressed_;
    FcitxWriter fcitxWriter_;
    Foreground writeSource_;
    Foreground writeHost_;
    QString writeSelection_;
    QString writeTransaction_;
    QString writeText_;
    QString writeOriginalText_;
    qint64 writeDeadline_ = 0;
    qint64 writeStartedAt_ = 0;
    QString writeFocusStage_;
    bool fcitxEnabled_ = true;
    bool fcitxDispatched_ = false;
    bool writeCompatibility_ = false;
    qint64 pressedAt_ = 0;
    qint64 captureDeadline_ = 0;
    int horizontal_ = 0;
    int vertical_ = 0;
    bool enabled_ = false;
    bool primaryCompatibility_ = true;
    bool available_ = false;
    bool diagnosticOnly_ = false;
    bool uosCompatibilityExperiment_ = false;
    bool wpsWriterPrimary_ = false;
    QString selectionBackend_ = "x11";
    bool registering_ = false;
    bool lockKnown_ = false;
    bool locked_ = true;
    quint64 lockEpoch_ = 0;
    bool lockQuery_ = false;
    xcb_connection_t *x11_ = nullptr;
    xcb_window_t root_ = XCB_WINDOW_NONE;
    xcb_window_t sourceWindow_ = XCB_WINDOW_NONE;
    xcb_atom_t activeAtom_ = XCB_ATOM_NONE;
    xcb_atom_t pidAtom_ = XCB_ATOM_NONE;
    QSet<QString> hidden_;
    QSet<quint32> internalWindows_;
    bool internalPress_ = false;
    bool released_ = false;
    bool readPending_ = false;
    bool primaryPending_ = false;
    bool primaryWakePending_ = false;
    QTimer debounce_;
};
}
