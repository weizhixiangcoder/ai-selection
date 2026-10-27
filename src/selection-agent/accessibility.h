#pragma once
#include <QThread>
#include <QJsonObject>
#include <atomic>

namespace Selection {
class Accessibility final : public QThread {
    Q_OBJECT
public:
    explicit Accessibility(QObject *parent = nullptr);
    ~Accessibility() override;
    void beginCapture(qint64 pid, qint64 since, const QString &candidate, int horizontal, int vertical);
    void cancelCapture();
    void capture(qint64 pid, qint64 since, const QString &candidate, int horizontal = 0, int vertical = 0, bool primaryFresh = false);
#ifdef SELECTION_TEST_PROBE
    void suppressSelectionEvents();
    void probe(qint64 pid, const QString &control, bool passwordPoint = false);
    void probePoint(qint64 pid, int horizontal, int vertical);
#endif
    void setEnabled(bool enabled);
    static qint64 monotonicMs();
signals:
    void initialized(bool available);
    void captured(const QString &candidate, const QJsonObject &result);
#ifdef SELECTION_TEST_PROBE
    void baselinePrepared(const QString &candidate, bool available);
#endif
protected:
    void run() override;
private:
    struct Backend;
    Backend *backend_ = nullptr;
    std::atomic_bool ready_ = false;
};
}
