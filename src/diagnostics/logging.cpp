#include "logging.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSet>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <mutex>

namespace Selection::Log {
static std::atomic<Level> currentLevel{Level::Off};
static std::atomic<bool> agentProcess{false};
static std::atomic<qint64> sequence{0};
static std::mutex outputMutex;
bool parseLevel(const QString &name, Level &result)
{
    if (name == "off") result = Level::Off;
    else if (name == "error") result = Level::Error;
    else if (name == "info") result = Level::Info;
    else if (name == "debug") result = Level::Debug;
    else return false;
    return true;
}
QString levelName(Level value)
{
    switch (value) {
    case Level::Off: return "off";
    case Level::Error: return "error";
    case Level::Info: return "info";
    case Level::Debug: return "debug";
    }
    return "off";
}
Level level() { return currentLevel.load(); }
void setLevel(Level value) { currentLevel.store(value); }
void setAgent(bool agent) { agentProcess.store(agent); }
qint64 nextRequestId() { return ++sequence; }
QByteArray encode(Level severity, const char *event, const QJsonObject &fields)
{
    static const QRegularExpression eventPattern("\\A[a-z][a-z0-9_.]{0,79}\\z");
    static const QRegularExpression codePattern("\\A[A-Z][A-Z0-9_]{0,63}\\z");
    static const QSet<QString> numbers = {"request_id", "elapsed_ms", "http_status", "network_error", "exit_code", "exit_status",
        "x11_timestamp", "selection_timestamp", "observed_ms"};
    static const QSet<QString> flags = {"enabled", "known", "locked", "available", "diagnostic", "success", "key_present",
        "compatibility_route", "wps_writer_match", "read_only", "fcitx_enabled", "embedded", "blocked",
        "session_match", "selection_match", "source_alive", "text_valid"};
    static const QSet<QString> phases = {"preflight", "credentials_verified", "validated", "request_started", "response_headers",
        "streaming", "completed", "failed"};
    const auto monotonic = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    QJsonObject record{{"timestamp", QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)}, {"monotonic_ms", double(monotonic)},
        {"pid", double(QCoreApplication::applicationPid())}, {"component", agentProcess.load() ? "agent" : "app"},
        {"level", levelName(severity)}, {"event", eventPattern.match(QString::fromLatin1(event)).hasMatch() ? event : "invalid_event"}};
    for (auto field = fields.begin(); field != fields.end(); ++field) {
        if (numbers.contains(field.key()) && field.value().isDouble()) record.insert(field.key(), field.value());
        else if (flags.contains(field.key()) && field.value().isBool()) record.insert(field.key(), field.value());
        else if (field.key() == "code" && field.value().isString())
            record.insert(field.key(), codePattern.match(field.value().toString()).hasMatch() ? field.value().toString() : "REDACTED");
        else if (field.key() == "mode" && (field.value() == "local" || field.value() == "cloud")) record.insert(field.key(), field.value());
        else if (field.key() == "phase" && field.value().isString() && phases.contains(field.value().toString())) record.insert(field.key(), field.value());
        else if (field.key() == "method" && (field.value() == "atspi" || field.value() == "primary" || field.value() == "primary-compat")) record.insert(field.key(), field.value());
    }
    return QJsonDocument(record).toJson(QJsonDocument::Compact) + char(10);
}
void write(Level severity, const char *event, const QJsonObject &fields)
{
    const auto threshold = currentLevel.load();
    if (severity == Level::Off || threshold == Level::Off || int(severity) > int(threshold)) return;
    const auto bytes = encode(severity, event, fields);
    const std::lock_guard<std::mutex> guard(outputMutex);
    std::fwrite(bytes.constData(), 1, size_t(bytes.size()), stderr);
    std::fflush(stderr);
}
}
