#pragma once
#include <QByteArray>
#include <QVector>
#include <QString>
#include <xcb/xcb.h>

namespace Selection {
struct X11SourceIdentity {
    qint64 pid = 0;
    quint32 window = 0;
    QString executable;
    QString startTime;
};
class X11SelectionSource {
public:
    X11SelectionSource(xcb_connection_t *connection, xcb_window_t root);
    ~X11SelectionSource();
    bool bind(xcb_window_t host, int horizontal, int vertical);
    void clear();
    bool valid() const;
    bool embedded() const;
    bool wpsWriter() const;
    bool watches(xcb_window_t window) const;
    bool containsPoint(int horizontal, int vertical) const;
    const X11SourceIdentity &host() const;
    const X11SourceIdentity &document() const;
    static X11SourceIdentity identity(xcb_connection_t *connection, xcb_window_t window, bool verifyClient);
    static bool matchesWpsWriter(const X11SourceIdentity &host, const X11SourceIdentity &document, const QByteArray &windowClass);
private:
    xcb_connection_t *connection_;
    xcb_window_t root_;
    X11SourceIdentity host_;
    X11SourceIdentity document_;
    QVector<xcb_window_t> path_;
};
}
