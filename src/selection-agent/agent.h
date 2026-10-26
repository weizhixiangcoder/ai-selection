#pragma once
#include "ipc/channel.h"
#include "accessibility.h"
#include "primaryselection.h"
#include <QTimer>
#include <QSet>
#include <xcb/xcb.h>
#include <memory>

namespace Selection {
class Agent : public QObject {
    Q_OBJECT
public:
    Agent(qintptr descriptor, bool diagnosticOnly, QObject *parent = nullptr);
    ~Agent() override;
private slots:
    void buttonPress(int button, int horizontal, int vertical, const QString &area);
    void buttonRelease(int button, int horizontal, int vertical, const QString &area);
    void lockedChanged(bool locked);
private:
    void policy(const QJsonObject &message);
    void registerMonitor();
    void unregisterMonitor();
    void send(const QString &type, const QJsonObject &payload = {});
    void initializeDesktopGuards();
    void queryLockState();
    void invalidate(const QString &reason);
    void drainXEvents();
    void finishSelection(const QJsonObject &result);
    void rejectSelection(const QString &code);
    quint32 property(quint32 window, quint32 atom) const;
    bool pointerIsOurs() const;
    bool windowIsOurs(quint32 window) const;
    struct Foreground { qint64 pid = 0; quint32 window = 0; QString executable; QString startTime; };
    Foreground foreground() const;
    Channel channel_;
    Accessibility accessibility_;
    std::unique_ptr<PrimarySelection> primarySelection_;
    QTimer primaryTimeout_;
    QString generation_;
    QString monitorService_;
    QString monitorPath_;
    QString area_;
    QString candidate_;
    QString session_;
    Foreground pressed_;
    qint64 pressedAt_ = 0;
    qint64 captureDeadline_ = 0;
    int horizontal_ = 0;
    int vertical_ = 0;
    bool enabled_ = false;
    bool available_ = false;
    bool diagnosticOnly_ = false;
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
    QTimer debounce_;
};
}
