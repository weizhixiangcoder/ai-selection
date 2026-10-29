#pragma once
#include <QByteArray>
#include <QString>
#include <QObject>
#include <xcb/xcb.h>
#include <functional>

namespace Selection {
class PrimarySelection : public QObject {
    Q_OBJECT
public:
    explicit PrimarySelection(xcb_connection_t *connection, xcb_window_t root);
    ~PrimarySelection();
    bool available() const;
    void arm(xcb_timestamp_t timestamp = XCB_CURRENT_TIME);
    void cancel();
    bool freshFor(qint64 pid, qint64 since) const;
    QString freshnessStatus(qint64 pid, qint64 since) const;
    bool handle(const xcb_generic_event_t *event);
    bool request(qint64 pid, qint64 since, std::function<void(const QString &)> callback);
signals:
    void ownerChanged();
private:
    bool updateOwner(xcb_window_t owner, xcb_timestamp_t timestamp, qint64 changedAt);
    qint64 ownerPid(xcb_window_t owner) const;
    xcb_connection_t *connection_ = nullptr;
    xcb_window_t root_ = XCB_WINDOW_NONE;
    xcb_window_t requestWindow_ = XCB_WINDOW_NONE;
    xcb_window_t owner_ = XCB_WINDOW_NONE;
    xcb_atom_t primary_ = XCB_ATOM_NONE;
    xcb_atom_t utf8_ = XCB_ATOM_NONE;
    xcb_atom_t property_ = XCB_ATOM_NONE;
    uint8_t fixesEventBase_ = 0;
    qint64 ownerPid_ = 0;
    qint64 ownerChangedAt_ = 0;
    xcb_timestamp_t ownerTimestamp_ = XCB_CURRENT_TIME;
    qint64 pendingPid_ = 0;
    qint64 pendingSince_ = 0;
    std::function<void(const QString &)> pendingCallback_;
    quint64 revision_ = 0;
    quint64 baseline_ = 0;
    quint64 armedRevision_ = 0;
    xcb_timestamp_t pressTimestamp_ = XCB_CURRENT_TIME;
    quint64 pendingRevision_ = 0;
};
}
