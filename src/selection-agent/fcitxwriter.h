#pragma once
#include <QObject>
#include <QDBusError>
#include <QVariant>
#include <functional>

namespace Selection {
class FcitxWriter final : public QObject {
    Q_OBJECT
public:
    explicit FcitxWriter(QObject *parent = nullptr);
    void capture(const QString &selection, const QString &program, std::function<void(bool)> callback);
    void prepareCurrent(std::function<void(bool)> callback);
    void commitCurrent(const QString &selection, const QString &program, const QString &text,
                       std::function<void(const QString &)> callback, std::function<bool()> beforeSend = {});
    void check(std::function<void(const QString &)> callback);
    void commit(const QString &text, std::function<void(const QString &)> callback);
    void cancel();
private:
    void call(const QString &destination, const QString &method, const QVariantList &arguments,
              std::function<void(const QString &, QDBusError::ErrorType)> callback);
    void resolveOwner(std::function<void(const QString &)> callback);
    QString owner_;
    QString token_;
    QString currentOwner_;
    quint64 currentEpoch_ = 0;
    quint64 epoch_ = 0;
};
}
