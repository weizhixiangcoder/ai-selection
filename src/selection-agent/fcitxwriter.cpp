#include "fcitxwriter.h"
#include "diagnostics/logging.h"
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QElapsedTimer>
#include <QRegularExpression>
#include <QSet>
#include <QXmlStreamReader>
#include <utility>

namespace Selection {
static const QString Service = "org.deepin.AISelection.FcitxBridge1";
static bool validToken(const QString &token)
{
    static const QRegularExpression pattern("\\A[0-9a-f]{32}\\z");
    return pattern.match(token).hasMatch();
}
static QString transportCode(QDBusError::ErrorType error)
{
    if (error == QDBusError::NoReply || error == QDBusError::Timeout || error == QDBusError::TimedOut)
        return "DBUS_TIMEOUT";
    if (error == QDBusError::ServiceUnknown) return "DBUS_SERVICE_UNAVAILABLE";
    return "DBUS_ERROR";
}
static void captureDiagnostic(const char *event, qint64 request, const QElapsedTimer &timer, const QString &code)
{
    Log::write(Log::Level::Info, event, {{"request_id", request}, {"elapsed_ms", timer.elapsed()}, {"code", code}});
}
static bool supportsCommitCurrent(const QString &xml)
{
    QXmlStreamReader reader(xml);
    bool supported = false;
    unsigned int matches = 0;
    if (!reader.readNextStartElement() || reader.name() != QLatin1String("node")) return false;
    while (reader.readNextStartElement()) {
        if (reader.name() != QLatin1String("interface") || reader.attributes().value("name") != Service) {
            reader.skipCurrentElement();
            continue;
        }
        while (reader.readNextStartElement()) {
            if (reader.name() != QLatin1String("method") || reader.attributes().value("name") != QLatin1String("CommitCurrent")) {
                reader.skipCurrentElement();
                continue;
            }
            ++matches;
            QString inputs;
            QString outputs;
            bool valid = true;
            while (reader.readNextStartElement()) {
                if (reader.name() == QLatin1String("arg")) {
                    const auto direction = reader.attributes().value("direction");
                    const auto type = reader.attributes().value("type");
                    if (type != QLatin1String("s")) valid = false;
                    if (direction.isEmpty() || direction == QLatin1String("in")) inputs += type;
                    else if (direction == QLatin1String("out")) outputs += type;
                    else valid = false;
                }
                reader.skipCurrentElement();
            }
            supported = valid && inputs == QLatin1String("sss") && outputs == QLatin1String("s");
        }
    }
    while (!reader.atEnd()) reader.readNext();
    return !reader.hasError() && supported && matches == 1;
}
FcitxWriter::FcitxWriter(QObject *parent) : QObject(parent)
{
    auto *watcher = new QDBusServiceWatcher(Service, QDBusConnection::sessionBus(),
        QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(watcher, &QDBusServiceWatcher::serviceOwnerChanged, this,
        [this](const QString &, const QString &, const QString &) {
            ++currentEpoch_;
            currentOwner_.clear();
        });
}
void FcitxWriter::resolveOwner(std::function<void(const QString &)> callback)
{
    auto message = QDBusMessage::createMethodCall("org.freedesktop.DBus", "/org/freedesktop/DBus",
        "org.freedesktop.DBus", "GetNameOwner");
    message << Service;
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message, 500), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [watcher, callback = std::move(callback)] {
        const QDBusPendingReply<QString> reply = *watcher;
        callback(!reply.isError() && reply.value().startsWith(':') ? reply.value() : QString{});
        watcher->deleteLater();
    });
}
void FcitxWriter::prepareCurrent(std::function<void(bool)> callback)
{
    currentOwner_.clear();
    const auto epoch = ++currentEpoch_;
    resolveOwner([this, epoch, callback](const QString &owner) {
        if (epoch != currentEpoch_ || owner.isEmpty()) { callback(false); return; }
        auto message = QDBusMessage::createMethodCall(owner, "/org/deepin/AISelection/FcitxBridge1",
            "org.freedesktop.DBus.Introspectable", "Introspect");
        auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message, 500), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, epoch, owner, callback] {
            const QDBusPendingReply<QString> reply = *watcher;
            watcher->deleteLater();
            if (epoch != currentEpoch_ || reply.isError() || !supportsCommitCurrent(reply.value())) {
                callback(false);
                return;
            }
            resolveOwner([this, epoch, owner, callback](const QString &current) {
                const bool ready = epoch == currentEpoch_ && current == owner;
                if (ready) currentOwner_ = owner;
                callback(ready);
            });
        });
    });
}
void FcitxWriter::commitCurrent(const QString &selection, const QString &program, const QString &text,
                               std::function<void(const QString &)> callback, std::function<bool()> beforeSend)
{
    const auto owner = std::exchange(currentOwner_, {});
    if (owner.isEmpty()) { callback("LEASE_INVALID"); return; }
    const auto epoch = ++currentEpoch_;
    resolveOwner([this, epoch, owner, selection, program, text, callback, beforeSend](const QString &current) {
        if (epoch != currentEpoch_ || current != owner) { callback("LEASE_INVALID"); return; }
        if ((beforeSend && !beforeSend()) || epoch != currentEpoch_) { callback("TARGET_CHANGED"); return; }
        call(owner, "CommitCurrent", {selection, program, text}, [callback](const QString &status, QDBusError::ErrorType error) {
            static const QSet<QString> statuses = {"COMMIT_SENT", "CURRENT_CALLER_INVALID", "CURRENT_INPUT_INVALID",
                "CURRENT_NO_CONTEXT", "CURRENT_NOT_FOCUSED", "CURRENT_PROTECTED", "CURRENT_TERMINAL",
                "CURRENT_PROGRAM_MISMATCH", "CURRENT_SELECTION_MISMATCH", "OUTPUT_INVALID", "OUTCOME_UNKNOWN"};
            callback(error == QDBusError::NoError && statuses.contains(status) ? status : "OUTCOME_UNKNOWN");
        });
    });
}
void FcitxWriter::call(const QString &destination, const QString &method, const QVariantList &arguments,
                       std::function<void(const QString &, QDBusError::ErrorType)> callback)
{
    auto message = QDBusMessage::createMethodCall(destination,
        "/org/deepin/AISelection/FcitxBridge1", Service, method);
    message.setArguments(arguments);
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message, 500), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [watcher, callback = std::move(callback)] {
        const QDBusPendingReply<QString> reply = *watcher;
        callback(reply.isError() ? QString{} : reply.value(), reply.error().type());
        watcher->deleteLater();
    });
}
void FcitxWriter::capture(const QString &selection, const QString &program, std::function<void(bool)> callback)
{
    cancel();
    const auto epoch = epoch_;
    const auto request = Log::nextRequestId();
    QElapsedTimer timer;
    timer.start();
    auto message = QDBusMessage::createMethodCall("org.freedesktop.DBus", "/org/freedesktop/DBus",
        "org.freedesktop.DBus", "GetNameOwner");
    message << Service;
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message, 500), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, epoch, request, timer, selection, program, callback] {
        const QDBusPendingReply<QString> reply = *watcher;
        watcher->deleteLater();
        if (epoch != epoch_) {
            captureDiagnostic("writeback.capture.owner", request, timer, "CAPTURE_CANCELLED");
            return;
        }
        if (reply.isError() || reply.value().isEmpty()) {
            const auto code = reply.error().name() == "org.freedesktop.DBus.Error.NameHasNoOwner" ? QString("OWNER_MISSING")
                : reply.isError() ? transportCode(reply.error().type()) : QString("OWNER_INVALID");
            captureDiagnostic("writeback.capture.owner", request, timer, code);
            callback(false);
            return;
        }
        captureDiagnostic("writeback.capture.owner", request, timer, "OWNER_READY");
        owner_ = reply.value();
        const auto owner = owner_;
        QElapsedTimer captureTimer;
        captureTimer.start();
        call(owner, "Capture", {selection, program}, [this, epoch, owner, request, captureTimer, callback](
            const QString &token, QDBusError::ErrorType error) {
            const bool accepted = error == QDBusError::NoError && validToken(token);
            if (epoch != epoch_) {
                captureDiagnostic("writeback.capture.reply", request, captureTimer, "CAPTURE_CANCELLED");
                if (accepted) call(owner, "Cancel", {token}, [](const QString &, QDBusError::ErrorType) {});
                return;
            }
            static const QSet<QString> reasons = {"CAPTURE_CALLER_INVALID", "CAPTURE_INPUT_INVALID", "CAPTURE_NO_CONTEXT",
                "CAPTURE_PROTECTED", "CAPTURE_TERMINAL", "CAPTURE_NOT_FOCUSED", "CAPTURE_PROGRAM_MISMATCH",
                "CAPTURE_SELECTION_MISMATCH", "CAPTURE_CAPACITY", "CAPTURE_RANDOM_FAILED"};
            const auto code = error != QDBusError::NoError ? transportCode(error) : accepted ? QString("CAPTURE_READY")
                : token.isEmpty() ? QString("CAPTURE_LEGACY_REJECTED") : reasons.contains(token) ? token
                : QString("CAPTURE_PROTOCOL_INVALID");
            captureDiagnostic("writeback.capture.reply", request, captureTimer, code);
            if (accepted) token_ = token;
            callback(!token_.isEmpty());
        });
    });
}
void FcitxWriter::check(std::function<void(const QString &)> callback)
{
    if (token_.isEmpty()) { callback("LEASE_INVALID"); return; }
    const auto epoch = epoch_;
    call(owner_, "Check", {token_}, [this, epoch, callback](const QString &status, QDBusError::ErrorType error) {
        if (epoch == epoch_) callback(error == QDBusError::NoError ? status : "BRIDGE_UNAVAILABLE");
    });
}
void FcitxWriter::commit(const QString &text, std::function<void(const QString &)> callback)
{
    if (token_.isEmpty()) { callback("LEASE_INVALID"); return; }
    const auto token = std::exchange(token_, {});
    call(owner_, "Commit", {token, text}, [callback](const QString &status, QDBusError::ErrorType error) {
        static const QSet<QString> statuses = {"COMMIT_SENT", "LEASE_INVALID", "LEASE_EXPIRED", "TARGET_BLOCKED",
            "TARGET_NOT_FOCUSED", "SELECTION_CHANGED", "OUTPUT_INVALID", "OUTCOME_UNKNOWN"};
        callback(error == QDBusError::NoError && statuses.contains(status) ? status : "OUTCOME_UNKNOWN");
    });
}
void FcitxWriter::cancel()
{
    ++currentEpoch_;
    currentOwner_.clear();
    ++epoch_;
    if (!token_.isEmpty()) call(owner_, "Cancel", {token_}, [](const QString &, QDBusError::ErrorType) {});
    token_.clear();
    owner_.clear();
}
}
