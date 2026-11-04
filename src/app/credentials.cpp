#include "credentials.h"
#include "diagnostics/logging.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QThread>
#include <QUuid>
#include <memory>
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace Selection {
namespace {
bool validKey(const QString &key)
{
    return !key.trimmed().isEmpty() && key.size() <= 8192 && !key.contains(QChar(0))
        && !key.contains(QLatin1Char(13)) && !key.contains(QLatin1Char(10));
}
class CredentialFile {
public:
    ~CredentialFile()
    {
        if (descriptor_ >= 0) ::close(descriptor_);
        if (directory_ >= 0) ::close(directory_);
    }
    bool open(const QString &path, bool create = false)
    {
        if (path.contains(QChar(0))) return false;
        const auto parts = QDir::cleanPath(QFileInfo(path).absoluteFilePath()).split('/', Qt::SkipEmptyParts);
        if (parts.isEmpty()) return false;
        directory_ = ::open("/", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        if (directory_ < 0) return false;
        for (qsizetype index = 0; index + 1 < parts.size(); ++index) {
            const auto name = QFile::encodeName(parts[index]);
            int next = openat(directory_, name.constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
            if (next < 0 && errno == ENOENT && create) {
                if (mkdirat(directory_, name.constData(), 0700) != 0 && errno != EEXIST) return false;
                next = openat(directory_, name.constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
            }
            if (next < 0) return !create && errno == ENOENT;
            ::close(directory_);
            directory_ = next;
        }
        name_ = QFile::encodeName(parts.last());
        struct stat directoryMetadata {};
        if (fstat(directory_, &directoryMetadata) != 0 || directoryMetadata.st_uid != getuid()
            || (directoryMetadata.st_mode & 0022) != 0) return false;
        if (fchmod(directory_, 0700) != 0) return false;
        descriptor_ = openat(directory_, name_.constData(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
        if (descriptor_ < 0) return errno == ENOENT;
        if (fstat(descriptor_, &metadata_) != 0 || !S_ISREG(metadata_.st_mode) || metadata_.st_uid != getuid()
            || metadata_.st_nlink != 1 || metadata_.st_size < 0 || metadata_.st_size > 16384
            || fchmod(descriptor_, 0600) != 0 || fstat(descriptor_, &metadata_) != 0) return false;
        return true;
    }
    bool exists() const { return descriptor_ >= 0; }
    bool read(const QString &endpoint, QString &key, QString &error)
    {
        QFile file;
        if (!file.open(descriptor_, QIODevice::ReadOnly, QFileDevice::DontCloseHandle)) {
            error = "CONFIG_READ_FAILED"; return false;
        }
        QJsonParseError parsing;
        const auto data = file.read(16385);
        const auto document = QJsonDocument::fromJson(data, &parsing);
        const auto record = document.object();
        key = record.value("api_key").toString();
        if (file.error() != QFileDevice::NoError || data.size() > 16384 || parsing.error != QJsonParseError::NoError
            || !document.isObject() || record.value("version").toDouble() != 1 || !validKey(key)
            || !record.value("endpoint").isString()) {
            error = "CONFIG_INVALID"; return false;
        }
        if (record.value("endpoint").toString() != endpoint) { error = "CONFIG_ENDPOINT_MISMATCH"; return false; }
        return true;
    }
    bool write(const QByteArray &data)
    {
        const auto temporary = name_ + '.' + QUuid::createUuid().toByteArray(QUuid::Id128) + ".tmp";
        const auto descriptor = openat(directory_, temporary.constData(),
            O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW, 0600);
        if (descriptor < 0) return false;
        bool success = false;
        {
            QFile file;
            if (file.open(descriptor, QIODevice::WriteOnly, QFileDevice::AutoCloseHandle)) {
                success = fchmod(descriptor, 0600) == 0 && file.write(data) == data.size()
                    && file.flush() && fsync(descriptor) == 0;
            } else ::close(descriptor);
        }
        success = success && unchanged() && renameat(directory_, temporary.constData(), directory_, name_.constData()) == 0;
        if (!success) unlinkat(directory_, temporary.constData(), 0);
        return success;
    }
    bool remove()
    {
        if (!exists()) return true;
        return unchanged() && unlinkat(directory_, name_.constData(), 0) == 0;
    }
private:
    bool unchanged() const
    {
        struct stat current {};
        const auto result = fstatat(directory_, name_.constData(), &current, AT_SYMLINK_NOFOLLOW);
        if (!exists()) return result != 0 && errno == ENOENT;
        return result == 0 && current.st_dev == metadata_.st_dev && current.st_ino == metadata_.st_ino
            && current.st_size == metadata_.st_size && current.st_nlink == 1
            && current.st_mtim.tv_sec == metadata_.st_mtim.tv_sec && current.st_mtim.tv_nsec == metadata_.st_mtim.tv_nsec
            && current.st_ctim.tv_sec == metadata_.st_ctim.tv_sec && current.st_ctim.tv_nsec == metadata_.st_ctim.tv_nsec;
    }
    int directory_ = -1;
    int descriptor_ = -1;
    QByteArray name_;
    struct stat metadata_ {};
};
}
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
void Credentials::loadAsync(const QString &endpoint)
{
    const auto revision = ++revision_;
    struct Result { QString key; QString error; bool success = false; };
    const auto result = std::make_shared<Result>();
    const auto path = path_;
    auto *worker = QThread::create([endpoint, path, result] {
        Credentials credentials(nullptr, path);
        connect(&credentials, &Credentials::loaded, &credentials, [result](const QString &key, bool success) {
            result->key = key;
            result->success = success;
        });
        credentials.load(endpoint);
        result->error = credentials.error();
    });
    connect(worker, &QThread::finished, this, [this, revision, result] {
        if (revision != revision_) return;
        error_ = result->error;
        emit loaded(result->success ? result->key : QString(), result->success);
    });
    connect(worker, &QThread::finished, worker, &QObject::deleteLater);
    worker->start();
}
void Credentials::load(const QString &endpoint)
{
    ++revision_;
    Log::write(Log::Level::Debug, "credentials.load.start");
    error_.clear();
    if (endpoint.contains(QChar(0))) { error_ = "CONFIG_INVALID"; emit loaded({}, false); return; }
    CredentialFile file;
    if (!file.open(path_)) { error_ = "CONFIG_READ_FAILED"; emit loaded({}, false); return; }
    if (!file.exists()) { emit loaded({}, true); return; }
    QString key;
    const bool success = file.read(endpoint, key, error_);
    emit loaded(success ? key : QString(), success);
}
void Credentials::save(const QString &key, const QString &endpoint)
{
    ++revision_;
    Log::write(Log::Level::Debug, "credentials.save.start", {{"key_present", !key.isEmpty()}});
    error_.clear();
    if ((!key.isEmpty() && (!validKey(key) || endpoint.isEmpty())) || endpoint.contains(QChar(0))) {
        error_ = "CONFIG_INVALID"; emit saved(false); return;
    }
    const auto data = QJsonDocument(QJsonObject{{"version", 1}, {"endpoint", endpoint}, {"api_key", key}})
        .toJson(QJsonDocument::Compact);
    if (data.size() > 16384) { error_ = "CONFIG_INVALID"; emit saved(false); return; }
    CredentialFile file;
    if (!file.open(path_, !key.isEmpty())) { error_ = key.isEmpty() ? "CONFIG_DELETE_FAILED" : "CONFIG_WRITE_FAILED"; emit saved(false); return; }
    const bool success = key.isEmpty() ? file.remove() : file.write(data);
    if (!success) error_ = key.isEmpty() ? "CONFIG_DELETE_FAILED" : "CONFIG_WRITE_FAILED";
    emit saved(success);
}
}
