#include "channel.h"
#include "diagnostics/logging.h"
#include "domain/contracts.h"
#include <QJsonDocument>
#include <QJsonParseError>
#include <QtEndian>
#include <QUuid>
#include <QStringDecoder>

namespace Selection {
Channel::Channel(qintptr descriptor, QObject *parent) : QObject(parent)
{
    socket_.setReadBufferSize(MaximumFrameBytes + 4);
    connect(&socket_, &QLocalSocket::readyRead, this, &Channel::read);
    connect(&socket_, &QLocalSocket::disconnected, this, [this] { fail("IPC_DISCONNECTED"); });
    connect(&socket_, &QLocalSocket::errorOccurred, this, [this] { fail("IPC_SOCKET_ERROR"); });
    if (!socket_.setSocketDescriptor(descriptor))
        QMetaObject::invokeMethod(this, [this] { fail("IPC_DESCRIPTOR_INVALID"); }, Qt::QueuedConnection);
}
Channel::~Channel()
{
    disconnect(&socket_, nullptr, this, nullptr);
    socket_.abort();
}
bool Channel::isOpen() const { return !failed_ && socket_.state() == QLocalSocket::ConnectedState; }
void Channel::fail(const QString &code)
{
    if (failed_) return;
    Log::write(Log::Level::Error, "ipc.failed", {{"code", code}});
    failed_ = true;
    socket_.abort();
    buffer_.clear();
    emit failed(code);
}
bool Channel::send(const QJsonObject &message)
{
    const QByteArray payload = QJsonDocument(message).toJson(QJsonDocument::Compact);
    if (!isOpen() || payload.size() > MaximumFrameBytes || socket_.bytesToWrite() + payload.size() + 4 > MaximumFrameBytes * 2)
        return false;
    QByteArray frame(4, '\0');
    qToBigEndian<quint32>(quint32(payload.size()), frame.data());
    frame += payload;
    return socket_.write(frame) == frame.size();
}
void Channel::read()
{
    buffer_ += socket_.readAll();
    while (!failed_ && buffer_.size() >= 4) {
        const quint32 length = qFromBigEndian<quint32>(buffer_.constData());
        if (!length || length > MaximumFrameBytes) { fail("IPC_FRAME_LIMIT"); return; }
        if (buffer_.size() < qsizetype(length) + 4) return;
        QJsonParseError error;
        const auto payload = buffer_.mid(4, length);
        QStringDecoder utf8(QStringDecoder::Utf8);
        const auto validated = utf8.decode(payload);
        Q_UNUSED(validated);
        const auto document = QJsonDocument::fromJson(payload, &error);
        buffer_.remove(0, length + 4);
        const auto message = document.object();
        if (utf8.hasError() || error.error != QJsonParseError::NoError || !document.isObject()
            || message.value("version").toInt() != 1 || !message.value("type").isString()
            || message.value("type").toString().isEmpty() || !message.value("agent_generation").isString()
            || !message.value("message_id").isString() || message.value("message_id").toString().isEmpty()
            || !message.value("payload").isObject()) {
            fail("IPC_PROTOCOL_INVALID"); return;
        }
        emit messageReceived(message);
    }
}
QJsonObject envelope(const QString &type, const QString &generation, const QJsonObject &payload)
{
    return {{"version", 1}, {"type", type}, {"message_id", QUuid::createUuid().toString(QUuid::WithoutBraces)},
        {"agent_generation", generation}, {"payload", payload}};
}
}
