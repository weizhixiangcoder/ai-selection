#include "ollamaprovider.h"
#include "diagnostics/logging.h"
#include "domain/contracts.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkProxy>
#include <QStringDecoder>

namespace Selection {
bool NdjsonDecoder::feed(const QByteArray &bytes)
{
    wireBytes_ += bytes.size();
    if (!error_.isEmpty()) return false;
    if (wireBytes_ > 2 * 1024 * 1024) { error_ = "RESPONSE_LIMIT"; return false; }
    buffer_ += bytes;
    while (buffer_.contains('\n')) {
        const auto newline = buffer_.indexOf('\n');
        QByteArray line = buffer_.first(newline);
        buffer_.remove(0, newline + 1);
        if (line.size() > 256 * 1024) { error_ = "EVENT_LIMIT"; return false; }
        if (line.endsWith('\r')) line.chop(1);
        if (line.isEmpty()) continue;
        if (done_) { error_ = "PROTOCOL_INVALID"; return false; }
        QStringDecoder utf8(QStringDecoder::Utf8);
        const QString validated = utf8.decode(line);
        Q_UNUSED(validated);
        QJsonParseError parsing;
        auto document = QJsonDocument::fromJson(line, &parsing);
        if (utf8.hasError() || parsing.error != QJsonParseError::NoError || !document.isObject()) {
            error_ = "PROTOCOL_INVALID"; return false;
        }
        const auto object = document.object();
        if (object.contains("error")) { error_ = "SERVICE_ERROR"; return false; }
        if (!object.value("done").isBool() || (object.contains("message") && !object.value("message").isObject())) {
            error_ = "PROTOCOL_INVALID"; return false;
        }
        const auto message = object.value("message").toObject();
        if ((!object.value("done").toBool() && !message.value("content").isString())
            || (message.contains("role") && message.value("role").toString() != "assistant")
            || (message.contains("tool_calls") && (!message.value("tool_calls").isArray() || !message.value("tool_calls").toArray().isEmpty()))) {
            error_ = "PROTOCOL_INVALID"; return false;
        }
        if (message.contains("content") && !message.value("content").isString()) { error_ = "PROTOCOL_INVALID"; return false; }
        text_ += message.value("content").toString();
        if (text_.toUtf8().size() > MaximumOutputBytes) { error_ = "OUTPUT_LIMIT"; return false; }
        if (object.value("done").toBool()) {
            if (object.value("done_reason").toString() != "stop") { error_ = "INCOMPLETE_OUTPUT"; return false; }
            done_ = true;
        }
    }
    if (buffer_.size() > 256 * 1024) { error_ = "EVENT_LIMIT"; return false; }
    return true;
}
bool NdjsonDecoder::finish()
{
    if (!buffer_.isEmpty() && !feed("\n")) return false;
    if (!done_ && error_.isEmpty()) error_ = "STREAM_INTERRUPTED";
    if (text_.trimmed().isEmpty() && error_.isEmpty()) error_ = "EMPTY_OUTPUT";
    return error_.isEmpty();
}
OllamaProvider::OllamaProvider(QObject *parent) : QObject(parent)
{
    network_.setProxy(QNetworkProxy::NoProxy);
    idle_.setSingleShot(true);
    deadline_.setSingleShot(true);
    connect(&idle_, &QTimer::timeout, this, [this] { fail("STREAM_TIMEOUT"); });
    connect(&deadline_, &QTimer::timeout, this, [this] { fail("TASK_TIMEOUT"); });
}
void OllamaProvider::start(const QUrl &endpoint, const QString &model, const QJsonArray &messages)
{
    cancel();
    decoder_ = {};
    requestId_ = Log::nextRequestId();
    elapsed_.start();
    firstOutput_ = false;
    terminal_ = false;
    Log::write(Log::Level::Info, "model.request.start", {{"request_id", requestId_}, {"mode", "local"}});
    if (!validLoopbackEndpoint(endpoint) || model.trimmed().isEmpty()) { fail("CONFIG_INVALID"); return; }
    QNetworkRequest request(endpoint);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(15000);
    reply_ = network_.post(request, QJsonDocument(QJsonObject{{"model", model}, {"messages", messages}, {"stream", true},
        {"options", QJsonObject{{"num_predict", 1024}}}}).toJson(QJsonDocument::Compact));
    auto *current = reply_;
    connect(current, &QNetworkReply::readyRead, this, [this, current] {
        if (reply_ != current) return;
        if (current->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 200) { fail("HTTP_ERROR"); return; }
        if (!decoder_.feed(current->readAll())) { fail(decoder_.error()); return; }
        if (!firstOutput_ && !decoder_.text().isEmpty()) {
            firstOutput_ = true;
            Log::write(Log::Level::Debug, "model.request.first_output", {{"request_id", requestId_}, {"mode", "local"}, {"elapsed_ms", elapsed_.elapsed()}});
        }
        idle_.start(15000);
        emit textChanged(decoder_.text());
    });
    connect(current, &QNetworkReply::finished, this, [this, current] {
        if (reply_ != current) return;
        const auto status = current->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status && status != 200) { fail("HTTP_ERROR"); return; }
        if (current->error() != QNetworkReply::NoError) { fail("LOCAL_UNAVAILABLE"); return; }
        if (!decoder_.feed(current->readAll()) || !decoder_.finish()) { fail(decoder_.error()); return; }
        const auto text = decoder_.text();
        terminal_ = true;
        Log::write(Log::Level::Info, "model.request.completed", {{"request_id", requestId_}, {"mode", "local"},
            {"elapsed_ms", elapsed_.elapsed()}, {"http_status", status}});
        cancel();
        emit completed(text);
    });
    idle_.start(15000);
    deadline_.start(60000);
}
void OllamaProvider::cancel()
{
    if (!terminal_) {
        Log::write(Log::Level::Info, "model.request.cancelled", {{"request_id", requestId_}, {"mode", "local"}, {"elapsed_ms", elapsed_.elapsed()}});
        terminal_ = true;
    }
    idle_.stop();
    deadline_.stop();
    if (!reply_) return;
    auto *previous = reply_;
    reply_ = nullptr;
    previous->disconnect(this);
    previous->abort();
    previous->deleteLater();
}
void OllamaProvider::fail(const QString &code)
{
    terminal_ = true;
    Log::write(Log::Level::Error, "model.request.failed", {{"request_id", requestId_}, {"mode", "local"}, {"code", code},
        {"elapsed_ms", elapsed_.isValid() ? elapsed_.elapsed() : 0},
        {"http_status", reply_ ? reply_->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() : 0},
        {"network_error", reply_ ? int(reply_->error()) : 0}});
    cancel();
    emit failed(code);
}
}
