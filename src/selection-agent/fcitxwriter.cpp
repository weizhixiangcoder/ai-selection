#include "fcitxwriter.h"
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QRegularExpression>
#include <QSet>
#include <utility>

namespace Selection {
static const QString Service = "org.deepin.AISelection.FcitxBridge1";
FcitxWriter::FcitxWriter(QObject *parent) : QObject(parent) {}
void FcitxWriter::call(const QString &destination, const QString &method, const QVariantList &arguments,
                       std::function<void(const QString &, bool)> callback)
{
    auto message = QDBusMessage::createMethodCall(destination,
        "/org/deepin/AISelection/FcitxBridge1", Service, method);
    message.setArguments(arguments);
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message, 500), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [watcher, callback = std::move(callback)] {
        const QDBusPendingReply<QString> reply = *watcher;
        callback(reply.isError() ? QString{} : reply.value(), !reply.isError());
        watcher->deleteLater();
    });
}
void FcitxWriter::capture(const QString &selection, const QString &program, std::function<void(bool)> callback)
{
    cancel();
    const auto epoch = epoch_;
    auto message = QDBusMessage::createMethodCall("org.freedesktop.DBus", "/org/freedesktop/DBus",
        "org.freedesktop.DBus", "GetNameOwner");
    message << Service;
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message, 500), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, epoch, selection, program, callback] {
        const QDBusPendingReply<QString> reply = *watcher;
        watcher->deleteLater();
        if (epoch != epoch_) return;
        if (reply.isError() || reply.value().isEmpty()) { callback(false); return; }
        owner_ = reply.value();
        const auto owner = owner_;
        call(owner, "Capture", {selection, program}, [this, epoch, owner, callback](const QString &token, bool success) {
            if (epoch != epoch_) {
                if (success && !token.isEmpty()) call(owner, "Cancel", {token}, [](const QString &, bool) {});
                return;
            }
            static const QRegularExpression pattern("^[0-9a-f]{32}$");
            if (success && pattern.match(token).hasMatch()) token_ = token;
            callback(!token_.isEmpty());
        });
    });
}
void FcitxWriter::check(std::function<void(const QString &)> callback)
{
    if (token_.isEmpty()) { callback("LEASE_INVALID"); return; }
    const auto epoch = epoch_;
    call(owner_, "Check", {token_}, [this, epoch, callback](const QString &status, bool success) {
        if (epoch == epoch_) callback(success ? status : "BRIDGE_UNAVAILABLE");
    });
}
void FcitxWriter::commit(const QString &text, std::function<void(const QString &)> callback)
{
    if (token_.isEmpty()) { callback("LEASE_INVALID"); return; }
    const auto token = std::exchange(token_, {});
    call(owner_, "Commit", {token, text}, [callback](const QString &status, bool success) {
        static const QSet<QString> statuses = {"COMMIT_SENT", "LEASE_INVALID", "LEASE_EXPIRED", "TARGET_BLOCKED",
            "TARGET_NOT_FOCUSED", "SELECTION_CHANGED", "OUTPUT_INVALID", "OUTCOME_UNKNOWN"};
        callback(success && statuses.contains(status) ? status : "OUTCOME_UNKNOWN");
    });
}
void FcitxWriter::cancel()
{
    ++epoch_;
    if (!token_.isEmpty()) call(owner_, "Cancel", {token_}, [](const QString &, bool) {});
    token_.clear();
    owner_.clear();
}
}
