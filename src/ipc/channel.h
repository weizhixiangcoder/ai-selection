#pragma once
#include <QJsonObject>
#include <QLocalSocket>

namespace Selection {
class Channel : public QObject {
    Q_OBJECT
public:
    explicit Channel(qintptr descriptor, QObject *parent = nullptr);
    ~Channel() override;
    bool send(const QJsonObject &message);
    bool isOpen() const;
signals:
    void messageReceived(const QJsonObject &message);
    void failed(const QString &code);
private:
    void read();
    void fail(const QString &code);
    QLocalSocket socket_;
    QByteArray buffer_;
    bool failed_ = false;
};
QJsonObject envelope(const QString &type, const QString &agentGeneration, const QJsonObject &payload = {});
}
