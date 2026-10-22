#pragma once
#include <QObject>

namespace Selection {
class Credentials : public QObject {
    Q_OBJECT
public:
    explicit Credentials(QObject *parent = nullptr, const QString &path = {});
    void load(const QString &endpoint);
    void save(const QString &key, const QString &endpoint);
    QString path() const { return path_; }
    QString error() const { return error_; }
signals:
    void loaded(const QString &key, bool success);
    void saved(bool success);
private:
    QString path_;
    QString error_;
};
}
