#pragma once
#include <QThread>
#include <QtGlobal>
#include <atomic>

namespace Selection {
class X11GestureSource final : public QThread {
    Q_OBJECT
public:
    explicit X11GestureSource(QObject *parent = nullptr);
    ~X11GestureSource() override;
    void stopMonitoring();
signals:
    void monitorReady(bool available);
    void escapePressed();
    void buttonPress(int button, int horizontal, int vertical, quint32 timestamp, qint64 observedAt);
    void buttonRelease(int button, int horizontal, int vertical, quint32 timestamp, qint64 observedAt);
protected:
    void run() override;
private:
    struct Backend;
    std::atomic_bool stopping_{false};
};
}
