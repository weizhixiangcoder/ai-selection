#include "openaiprovider.h"
#include "diagnostics/logging.h"
#include "domain/contracts.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringDecoder>

namespace Selection {
QString cloudEndpointError(const QUrl &endpoint)
{
    if (endpoint.isEmpty()) return "ENDPOINT_EMPTY";
    if (!endpoint.isValid()) return "ENDPOINT_INVALID";
    if (endpoint.scheme() != "https") return "ENDPOINT_HTTPS_REQUIRED";
    if (endpoint.host().isEmpty()) return "ENDPOINT_HOST_REQUIRED";
    if (!endpoint.userInfo().isEmpty()) return "ENDPOINT_CREDENTIALS_FORBIDDEN";
    if (endpoint.hasQuery()) return "ENDPOINT_QUERY_FORBIDDEN";
    if (endpoint.hasFragment()) return "ENDPOINT_FRAGMENT_FORBIDDEN";
    if (endpoint.port(443) <= 0) return "ENDPOINT_PORT_INVALID";
    if (!endpoint.path().endsWith("/responses")) return "ENDPOINT_RESPONSES_REQUIRED";
    return {};
}
bool validCloudEndpoint(const QUrl &endpoint) { return cloudEndpointError(endpoint).isEmpty(); }
bool cloudTextAllowed(const QString &selection, const QString &question)
{
    return classify(selection) == Privacy::Normal && classify(question) == Privacy::Normal;
}
bool ResponsesDecoder::event(const QByteArray &data)
{
    if (data == "[DONE]") return true;
    QStringDecoder utf8(QStringDecoder::Utf8);
    utf8.decode(data);
    QJsonParseError parsing;
    const auto document = QJsonDocument::fromJson(data, &parsing);
    if (utf8.hasError() || parsing.error != QJsonParseError::NoError || !document.isObject()) {
        error_ = "PROTOCOL_INVALID"; return false;
    }
    const auto object = document.object();
    const auto type = object.value("type").toString();
    if (completed_) { error_ = "PROTOCOL_INVALID"; return false; }
    if (type == "error" || type == "response.failed") { error_ = "SERVICE_ERROR"; return false; }
    if (type == "response.incomplete") { error_ = "INCOMPLETE_OUTPUT"; return false; }
    if (type.startsWith("response.refusal")) { error_ = "CONTENT_BLOCKED"; return false; }
    if (type == "response.output_text.delta") {
        if (!object.value("delta").isString()) { error_ = "PROTOCOL_INVALID"; return false; }
        text_ += object.value("delta").toString();
    } else if (type == "response.completed") {
        const auto response = object.value("response").toObject();
        if (response.value("status").toString() != "completed" || !response.value("output").isArray()) {
            error_ = "INCOMPLETE_OUTPUT"; return false;
        }
        QString finalText;
        for (const auto &value : response.value("output").toArray()) {
            const auto item = value.toObject();
            if (item.value("type").toString() == "reasoning") continue;
            if (item.value("type").toString() != "message" || item.value("role").toString() != "assistant"
                || item.value("status").toString() != "completed" || !item.value("content").isArray()) {
                error_ = "PROTOCOL_INVALID"; return false;
            }
            for (const auto &partValue : item.value("content").toArray()) {
                const auto part = partValue.toObject();
                if (part.value("type").toString() == "refusal") { error_ = "CONTENT_BLOCKED"; return false; }
                if (part.value("type").toString() != "output_text" || !part.value("text").isString()) {
                    error_ = "PROTOCOL_INVALID"; return false;
                }
                finalText += part.value("text").toString();
            }
        }
        if (!text_.isEmpty() && text_ != finalText) { error_ = "PROTOCOL_INVALID"; return false; }
        text_ = finalText;
        completed_ = true;
    }
    if (text_.toUtf8().size() > MaximumOutputBytes) { error_ = "OUTPUT_LIMIT"; return false; }
    return true;
}
bool ResponsesDecoder::feed(const QByteArray &bytes)
{
    if (!error_.isEmpty()) return false;
    received_ += bytes.size();
    if (received_ > 2 * 1024 * 1024) { error_ = "RESPONSE_LIMIT"; return false; }
    buffer_ += bytes;
    while (buffer_.contains('\n')) {
        const auto newline = buffer_.indexOf('\n');
        auto line = buffer_.first(newline);
        buffer_.remove(0, newline + 1);
        if (line.endsWith('\r')) line.chop(1);
        if (line.isEmpty() && !data_.isEmpty()) {
            auto data = data_;
            data_.clear();
            data.chop(1);
            if (!event(data)) return false;
        } else if (line.startsWith("data:")) {
            auto data = line.sliced(5);
            if (data.startsWith(' ')) data.remove(0, 1);
            data_ += data + '\n';
        }
        if (data_.size() > 512 * 1024) { error_ = "EVENT_LIMIT"; return false; }
    }
    if (buffer_.size() > 512 * 1024) { error_ = "EVENT_LIMIT"; return false; }
    return true;
}
bool ResponsesDecoder::finish()
{
    if ((!buffer_.isEmpty() || !data_.isEmpty()) && !feed("\n\n")) return false;
    if (!completed_ && error_.isEmpty()) error_ = "STREAM_INTERRUPTED";
    if (text_.trimmed().isEmpty() && error_.isEmpty()) error_ = "EMPTY_OUTPUT";
    return error_.isEmpty();
}
static QString httpError(int status)
{
    if (status == 401 || status == 403) return "AUTH_FAILED";
    if (status == 429) return "RATE_OR_QUOTA_LIMIT";
    return "HTTP_ERROR";
}
static QString networkError(QNetworkReply::NetworkError error)
{
    switch (error) {
    case QNetworkReply::HostNotFoundError: return "CLOUD_DNS_FAILED";
    case QNetworkReply::ProxyNotFoundError:
    case QNetworkReply::ProxyConnectionRefusedError:
    case QNetworkReply::ProxyConnectionClosedError:
    case QNetworkReply::ProxyTimeoutError:
    case QNetworkReply::ProxyAuthenticationRequiredError: return "CLOUD_PROXY_FAILED";
    case QNetworkReply::SslHandshakeFailedError: return "CLOUD_TLS_FAILED";
    case QNetworkReply::ConnectionRefusedError: return "CLOUD_CONNECTION_REFUSED";
    case QNetworkReply::TimeoutError: return "CLOUD_NETWORK_TIMEOUT";
    default: return "CLOUD_UNAVAILABLE";
    }
}
static QString replyError(QNetworkReply *reply)
{
    const auto code = networkError(reply->error());
    const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (code == "CLOUD_PROXY_FAILED" || status == 407) return "CLOUD_PROXY_FAILED";
    return status && status != 200 ? httpError(status) : code;
}
OpenAIProvider::OpenAIProvider(QObject *parent, QNetworkAccessManager *transport)
    : QObject(parent), transport_(transport ? transport : &network_)
{
    deadline_.setSingleShot(true);
    connect(&deadline_, &QTimer::timeout, this, [this] { fail("TASK_TIMEOUT"); });
}
void OpenAIProvider::start(const QUrl &endpoint, const QString &model, const QString &key, const QJsonArray &messages)
{
    cancel();
    decoder_ = {};
    requestId_ = Log::nextRequestId();
    elapsed_.start();
    firstOutput_ = false;
    headersReported_ = false;
    streamingReported_ = false;
    terminal_ = false;
    Log::write(Log::Level::Info, "model.request.start", {{"request_id", requestId_}, {"mode", "cloud"}});
    if (!validCloudEndpoint(endpoint) || model.trimmed().isEmpty() || key.trimmed().isEmpty()
        || key.contains('\r') || key.contains('\n')) { fail("CONFIG_INVALID"); return; }
    if (!reportPhase(Phase::Validated)) return;
    QNetworkRequest request(endpoint);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setRawHeader("Accept", "text/event-stream");
    request.setRawHeader("Authorization", "Bearer " + key.toUtf8());
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    request.setAttribute(QNetworkRequest::CacheSaveControlAttribute, false);
    request.setTransferTimeout(30000);
    QJsonObject payload{{"model", model}, {"input", messages}, {"stream", true}, {"store", false}, {"max_output_tokens", 2048}};
    if (model == "gpt-5-mini") payload.insert("reasoning", QJsonObject{{"effort", "minimal"}});
    reply_ = transport_->post(request, QJsonDocument(payload).toJson(QJsonDocument::Compact));
    reply_->setReadBufferSize(512 * 1024);
    auto *current = reply_;
    const auto requestId = requestId_;
    connect(current, &QNetworkReply::metaDataChanged, this, [this, current, requestId] {
        if (reply_ != current || terminal_ || requestId_ != requestId) return;
        reportHeaders(current);
    });
    connect(current, &QNetworkReply::readyRead, this, [this, current, requestId] {
        if (reply_ != current || terminal_ || requestId_ != requestId || !reportHeaders(current)) return;
        const auto status = current->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status != 200) { fail(replyError(current)); return; }
        if (!readResponse(current)) return;
        if (!firstOutput_ && !decoder_.text().isEmpty()) {
            firstOutput_ = true;
            Log::write(Log::Level::Debug, "model.request.first_output", {{"request_id", requestId_}, {"mode", "cloud"}, {"elapsed_ms", elapsed_.elapsed()}});
        }
        emit textChanged(decoder_.text());
    });
    connect(current, &QNetworkReply::finished, this, [this, current, requestId] {
        if (reply_ != current || terminal_ || requestId_ != requestId || !reportHeaders(current)) return;
        const auto status = current->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if ((status && status != 200) || current->error() != QNetworkReply::NoError) { fail(replyError(current)); return; }
        if (!readResponse(current)) return;
        if (!decoder_.finish()) { fail(decoder_.error()); return; }
        const auto text = decoder_.text();
        terminal_ = true;
        Log::write(Log::Level::Info, "model.request.completed", {{"request_id", requestId_}, {"mode", "cloud"},
            {"elapsed_ms", elapsed_.elapsed()}, {"http_status", status}});
        if (!reportPhase(Phase::Completed)) return;
        cancel();
        emit completed(text);
    });
    deadline_.start(60000);
    reportPhase(Phase::RequestStarted);
}
bool OpenAIProvider::reportPhase(Phase phase)
{
    static const char *const names[] = {"validated", "request_started", "response_headers", "streaming", "completed", "failed"};
    const auto name = QString::fromLatin1(names[int(phase)]);
    const auto requestId = requestId_;
    auto *current = reply_;
    const auto terminal = terminal_;
    const auto elapsedMs = elapsed_.isValid() ? elapsed_.elapsed() : 0;
    const auto httpStatus = current ? current->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() : 0;
    const auto networkError = current ? int(current->error()) : 0;
    Log::write(phase == Phase::Failed ? Log::Level::Error : Log::Level::Info, "model.request.phase",
        {{"request_id", requestId}, {"mode", "cloud"}, {"phase", name}, {"elapsed_ms", elapsedMs},
            {"http_status", httpStatus}, {"network_error", networkError}});
    emit phaseChanged(name, httpStatus, networkError, elapsedMs);
    return requestId_ == requestId && reply_ == current && terminal_ == terminal;
}
bool OpenAIProvider::reportHeaders(QNetworkReply *current)
{
    if (headersReported_ || current->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() <= 0) return true;
    headersReported_ = true;
    return reportPhase(Phase::ResponseHeaders);
}
bool OpenAIProvider::readResponse(QNetworkReply *current)
{
    const auto bytes = current->readAll();
    if (!bytes.isEmpty() && !streamingReported_) {
        streamingReported_ = true;
        if (!reportPhase(Phase::Streaming)) return false;
    }
    if (!decoder_.feed(bytes)) { fail(decoder_.error()); return false; }
    return true;
}
void OpenAIProvider::cancel()
{
    if (!terminal_) {
        Log::write(Log::Level::Info, "model.request.cancelled", {{"request_id", requestId_}, {"mode", "cloud"}, {"elapsed_ms", elapsed_.elapsed()}});
        terminal_ = true;
    }
    deadline_.stop();
    if (!reply_) return;
    auto *previous = reply_;
    reply_ = nullptr;
    previous->disconnect(this);
    previous->abort();
    previous->deleteLater();
}
void OpenAIProvider::fail(const QString &code)
{
    if (terminal_) return;
    terminal_ = true;
    Log::write(Log::Level::Error, "model.request.failed", {{"request_id", requestId_}, {"mode", "cloud"}, {"code", code},
        {"elapsed_ms", elapsed_.isValid() ? elapsed_.elapsed() : 0},
        {"http_status", reply_ ? reply_->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() : 0},
        {"network_error", reply_ ? int(reply_->error()) : 0}});
    if (!reportPhase(Phase::Failed)) return;
    cancel();
    emit failed(code);
}
}
