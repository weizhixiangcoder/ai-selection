#pragma once
#include <QJsonArray>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTimer>
#include <QElapsedTimer>

namespace Selection {
QString cloudEndpointError(const QUrl &endpoint);
bool validCloudEndpoint(const QUrl &endpoint);
bool cloudTextAllowed(const QString &selection, const QString &question);
class ResponsesDecoder {
public:
    bool feed(const QByteArray &bytes);
    bool finish();
    QString text() const { return text_; }
    QString error() const { return error_; }
private:
    bool event(const QByteArray &data);
    QByteArray buffer_;
    QByteArray data_;
    QString text_;
    QString error_;
    qsizetype received_ = 0;
    bool completed_ = false;
};
class OpenAIProvider : public QObject {
    Q_OBJECT
public:
    explicit OpenAIProvider(QObject *parent = nullptr, QNetworkAccessManager *transport = nullptr);
    void start(const QUrl &endpoint, const QString &model, const QString &key, const QJsonArray &messages);
    void cancel();
signals:
    void phaseChanged(QString phase, int httpStatus, int networkError, qint64 elapsedMs);
    void textChanged(const QString &text);
    void completed(const QString &text);
    void failed(const QString &code);
private:
    void fail(const QString &code);
    enum class Phase { Validated, RequestStarted, ResponseHeaders, Streaming, Completed, Failed };
    bool reportPhase(Phase phase);
    bool reportHeaders(QNetworkReply *current);
    bool readResponse(QNetworkReply *current);
    QNetworkAccessManager network_;
    QNetworkAccessManager *transport_;
    QNetworkReply *reply_ = nullptr;
    QTimer deadline_;
    ResponsesDecoder decoder_;
    QElapsedTimer elapsed_;
    qint64 requestId_ = 0;
    bool firstOutput_ = false;
    bool headersReported_ = false;
    bool streamingReported_ = false;
    bool terminal_ = true;
};
}
