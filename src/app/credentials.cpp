#include "credentials.h"
#include "diagnostics/logging.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace Selection {
Credentials::Credentials(QObject *parent, const QString &path) : QObject(parent),
    path_(path.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
        + "/ai-selection/credentials.json" : path)
{
    connect(this, &Credentials::loaded, this, [this](const QString &key, bool success) {
        Log::write(success ? Log::Level::Info : Log::Level::Error, "credentials.load.result",
            {{"success", success}, {"key_present", !key.isEmpty()}, {"code", success ? "OK" : error_}});
    });
    connect(this, &Credentials::saved, this, [this](bool success) {
        Log::write(success ? Log::Level::Info : Log::Level::Error, "credentials.save.result",
            {{"success", success}, {"code", success ? "OK" : error_}});
    });
}
void Credentials::load(const QString &endpoint)
{
    Log::write(Log::Level::Debug, "credentials.load.start");
    error_.clear();
    const auto filename = QFile::encodeName(path_);
    struct stat metadata {};
    if (lstat(filename.constData(), &metadata) != 0 && errno == ENOENT) { emit loaded({}, true); return; }
    const int descriptor = ::open(filename.constData(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (descriptor < 0) { error_ = "CONFIG_READ_FAILED"; emit loaded({}, false); return; }
    const bool safe = fstat(descriptor, &metadata) == 0 && S_ISREG(metadata.st_mode)
        && metadata.st_uid == getuid() && metadata.st_size <= 16384 && fchmod(descriptor, 0600) == 0;
    QFile file;
    if (!safe || !file.open(descriptor, QIODevice::ReadOnly, QFileDevice::AutoCloseHandle)) {
        ::close(descriptor);
        error_ = "CONFIG_READ_FAILED"; emit loaded({}, false); return;
    }
    QJsonParseError parsing;
    const auto document = QJsonDocument::fromJson(file.read(16385), &parsing);
    const auto record = document.object();
    const auto key = record.value("api_key").toString();
    if (parsing.error != QJsonParseError::NoError || !document.isObject()
        || record.value("version").toInt() != 1 || key.trimmed().isEmpty() || key.size() > 8192
        || key.contains(QLatin1Char(13)) || key.contains(QLatin1Char(10))) {
        error_ = "CONFIG_INVALID"; emit loaded({}, false); return;
    }
    if (record.value("endpoint").toString() != endpoint) {
        error_ = "CONFIG_ENDPOINT_MISMATCH"; emit loaded({}, false); return;
    }
    emit loaded(key, true);
}
void Credentials::save(const QString &key, const QString &endpoint)
{
    Log::write(Log::Level::Debug, "credentials.save.start", {{"key_present", !key.isEmpty()}});
    error_.clear();
    const QFileInfo target(path_);
    const auto directory = target.absolutePath();
    const auto directoryName = QFile::encodeName(directory);
    struct stat metadata {};
    if (!QDir().mkpath(directory) || lstat(directoryName.constData(), &metadata) != 0
        || !S_ISDIR(metadata.st_mode) || metadata.st_uid != getuid() || chmod(directoryName.constData(), 0700) != 0
        || target.isSymLink() || (target.exists() && (!target.isFile() || target.ownerId() != getuid()))) {
        error_ = "CONFIG_WRITE_FAILED"; emit saved(false); return;
    }
    if (key.isEmpty()) {
        const bool success = !target.exists() || QFile::remove(path_);
        if (!success) error_ = "CONFIG_DELETE_FAILED";
        emit saved(success); return;
    }
    if (key.trimmed().isEmpty() || key.size() > 8192 || key.contains(QLatin1Char(13)) || key.contains(QLatin1Char(10))) {
        error_ = "CONFIG_INVALID"; emit saved(false); return;
    }
    QSaveFile file(path_);
    const auto data = QJsonDocument(QJsonObject{{"version", 1}, {"endpoint", endpoint}, {"api_key", key}}).toJson(QJsonDocument::Compact);
    const bool success = file.open(QIODevice::WriteOnly)
        && file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner)
        && file.write(data) == data.size() && file.commit();
    if (!success) error_ = "CONFIG_WRITE_FAILED";
    emit saved(success);
}
}
