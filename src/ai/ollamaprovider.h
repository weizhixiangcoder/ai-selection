#pragma once
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTimer>
#include <QElapsedTimer>
#include <QJsonArray>

namespace Selection {
class NdjsonDecoder {
public:
    bool feed(const QByteArray &bytes);
    bool finish();
    QString text() const { return text_; }
    QString error() const { return error_; }
    bool done() const { return done_; }
private:
    QByteArray buffer_;
    QString text_;
    QString error_;
    qsizetype wireBytes_ = 0;
    bool done_ = false;
};
class OllamaProvider : public QObject {
    Q_OBJECT
public:
    explicit OllamaProvider(QObject *parent = nullptr);
    void start(const QUrl &endpoint, const QString &model, const QJsonArray &messages);
    void cancel();
signals:
    void textChanged(const QString &text);
    void completed(const QString &text);
    void failed(const QString &code);
private:
    void fail(const QString &code);
    QNetworkAccessManager network_;
    QNetworkReply *reply_ = nullptr;
    QTimer idle_;
    QTimer deadline_;
    NdjsonDecoder decoder_;
    QElapsedTimer elapsed_;
    qint64 requestId_ = 0;
    bool firstOutput_ = false;
    bool terminal_ = true;
};
}
