#include "fcitxwriter.h"
#include "diagnostics/logging.h"
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QElapsedTimer>
#include <QRegularExpression>
#include <QSet>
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
FcitxWriter::FcitxWriter(QObject *parent) : QObject(parent) {}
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
    ++epoch_;
    if (!token_.isEmpty()) call(owner_, "Cancel", {token_}, [](const QString &, QDBusError::ErrorType) {});
    token_.clear();
    owner_.clear();
}
}
