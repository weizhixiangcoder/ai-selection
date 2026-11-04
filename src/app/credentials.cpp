#include "credentials.h"
#include "diagnostics/logging.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QThread>
#include <memory>
#pragma push_macro("signals")
#undef signals
#include <libsecret/secret.h>
#pragma pop_macro("signals")
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace Selection {
namespace {
const SecretSchema *credentialSchema()
{
    static const auto schema = secret_schema_new("org.deepin.ai-selection.Credentials", SECRET_SCHEMA_NONE,
        "application", SECRET_SCHEMA_ATTRIBUTE_STRING, "endpoint", SECRET_SCHEMA_ATTRIBUTE_STRING, nullptr);
    return schema;
}
bool validKey(const QString &key)
{
    return !key.trimmed().isEmpty() && key.size() <= 8192 && !key.contains(QChar(0))
        && !key.contains(QLatin1Char(13)) && !key.contains(QLatin1Char(10));
}
class Keyring {
public:
    Keyring() : service_(secret_service_get_sync(SECRET_SERVICE_OPEN_SESSION, nullptr, &failure_)) {}
    ~Keyring()
    {
        if (service_) g_object_unref(service_);
        g_clear_error(&failure_);
    }
    bool available() const { return service_ && !failure_; }
    bool lookup(const QString &endpoint, QString &key, bool &found, QString &error, bool unlock = true)
    {
        const auto endpointBytes = endpoint.toUtf8();
        auto *attributes = secret_attributes_build(credentialSchema(), "application", "ai-selection",
            "endpoint", endpointBytes.constData(), nullptr);
        auto *items = secret_service_search_sync(service_, credentialSchema(), attributes,
            SecretSearchFlags(SECRET_SEARCH_ALL | SECRET_SEARCH_LOAD_SECRETS | (unlock ? SECRET_SEARCH_UNLOCK : 0)), nullptr, &failure_);
        g_hash_table_unref(attributes);
        found = items != nullptr;
        bool success = !failure_;
        for (auto *entry = items; success && entry; entry = entry->next) {
            auto *item = SECRET_ITEM(entry->data);
            auto *value = secret_item_get_secret(item);
            if (secret_item_get_locked(item) || !value) {
                error = "KEYRING_LOCKED";
                success = false;
            } else {
                gsize length = 0;
                const auto *bytes = secret_value_get(value, &length);
                const auto candidate = QString::fromUtf8(bytes, qsizetype(length));
                if (!validKey(candidate) || (entry != items && key != candidate)) {
                    error = "KEYRING_INVALID";
                    success = false;
                } else key = candidate;
            }
            if (value) secret_value_unref(value);
        }
        g_list_free_full(items, g_object_unref);
        if (failure_) error = "KEYRING_READ_FAILED";
        return success;
    }
    bool store(const QString &endpoint, const QString &key, bool migration, QString &error)
    {
        const auto endpointBytes = endpoint.toUtf8();
        auto keyBytes = key.toUtf8();
        auto *attributes = secret_attributes_build(credentialSchema(), "application", "ai-selection",
            "endpoint", endpointBytes.constData(), nullptr);
        auto *value = secret_value_new(keyBytes.constData(), keyBytes.size(), "text/plain");
        keyBytes.fill(0);
        bool success = false;
        if (migration) {
            auto *collection = secret_collection_for_alias_sync(service_, SECRET_COLLECTION_DEFAULT,
                SECRET_COLLECTION_NONE, nullptr, &failure_);
            if (!collection && !failure_) collection = secret_collection_create_sync(service_, "AI Selection",
                SECRET_COLLECTION_DEFAULT, SECRET_COLLECTION_CREATE_NONE, nullptr, &failure_);
            if (collection) {
                auto *item = secret_item_create_sync(collection, credentialSchema(), attributes, "AI Selection API Key",
                    value, SECRET_ITEM_CREATE_NONE, nullptr, &failure_);
                success = item != nullptr;
                if (item) g_object_unref(item);
                g_object_unref(collection);
            }
        } else {
            success = secret_service_store_sync(service_, credentialSchema(), attributes, SECRET_COLLECTION_DEFAULT,
                "AI Selection API Key", value, nullptr, &failure_);
        }
        secret_value_unref(value);
        g_hash_table_unref(attributes);
        if (!success || failure_) { error = "KEYRING_WRITE_FAILED"; return false; }
        QString verified;
        bool found = false;
        if (!lookup(endpoint, verified, found, error) || !found || verified != key) {
            error = "KEYRING_VERIFY_FAILED"; return false;
        }
        return true;
    }
    bool clear(QString &error)
    {
        auto *attributes = secret_attributes_build(credentialSchema(), "application", "ai-selection", nullptr);
        auto *items = secret_service_search_sync(service_, credentialSchema(), attributes,
            SecretSearchFlags(SECRET_SEARCH_ALL | SECRET_SEARCH_UNLOCK), nullptr, &failure_);
        bool success = !failure_;
        for (auto *entry = items; success && entry; entry = entry->next) {
            auto *item = SECRET_ITEM(entry->data);
            success = !secret_item_get_locked(item) && secret_item_delete_sync(item, nullptr, &failure_);
        }
        g_list_free_full(items, g_object_unref);
        if (success) {
            items = secret_service_search_sync(service_, credentialSchema(), attributes, SECRET_SEARCH_ALL, nullptr, &failure_);
            success = !failure_ && !items;
            g_list_free_full(items, g_object_unref);
        }
        g_hash_table_unref(attributes);
        if (!success) error = "KEYRING_DELETE_FAILED";
        return success;
    }
private:
    GError *failure_ = nullptr;
    SecretService *service_ = nullptr;
};
class LegacyFile {
public:
    ~LegacyFile()
    {
        if (descriptor_ >= 0) ::close(descriptor_);
        if (directory_ >= 0) ::close(directory_);
    }
    bool open(const QString &path)
    {
        const auto absolute = QFileInfo(path).absoluteFilePath();
        const auto parts = QDir::cleanPath(absolute).split('/', Qt::SkipEmptyParts);
        if (parts.isEmpty()) return false;
        directory_ = ::open("/", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        if (directory_ < 0) return false;
        for (qsizetype index = 0; index + 1 < parts.size(); ++index) {
            const auto name = QFile::encodeName(parts[index]);
            const int next = openat(directory_, name.constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
            if (next < 0) return errno == ENOENT;
            ::close(directory_);
            directory_ = next;
        }
        name_ = QFile::encodeName(parts.last());
        struct stat directoryMetadata {};
        if (fstat(directory_, &directoryMetadata) != 0 || directoryMetadata.st_uid != getuid()
            || (directoryMetadata.st_mode & 0022) != 0) return false;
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
    bool remove()
    {
        if (!exists()) return true;
        struct stat current {};
        return fstatat(directory_, name_.constData(), &current, AT_SYMLINK_NOFOLLOW) == 0
            && current.st_dev == metadata_.st_dev && current.st_ino == metadata_.st_ino
            && current.st_size == metadata_.st_size && current.st_nlink == 1
            && current.st_mtim.tv_sec == metadata_.st_mtim.tv_sec && current.st_mtim.tv_nsec == metadata_.st_mtim.tv_nsec
            && current.st_ctim.tv_sec == metadata_.st_ctim.tv_sec && current.st_ctim.tv_nsec == metadata_.st_ctim.tv_nsec
            && unlinkat(directory_, name_.constData(), 0) == 0;
    }
private:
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
        credentials.allowUnlock_ = false;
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
    Keyring keyring;
    if (!keyring.available()) { error_ = "KEYRING_UNAVAILABLE"; emit loaded({}, false); return; }
    QString key;
    bool found = false;
    if (!keyring.lookup(endpoint, key, found, error_, allowUnlock_)) { emit loaded({}, false); return; }
    if (found) {
        if (!allowUnlock_) { emit loaded(key, true); return; }
        LegacyFile legacy;
        QString legacyKey;
        QString legacyError;
        if (legacy.open(path_) && legacy.exists() && legacy.read(endpoint, legacyKey, legacyError) && !legacy.remove()) {
            error_ = "CONFIG_DELETE_FAILED"; emit loaded({}, false); return;
        }
        emit loaded(key, true); return;
    }
    LegacyFile legacy;
    if (!legacy.open(path_)) { error_ = "CONFIG_READ_FAILED"; emit loaded({}, false); return; }
    if (!legacy.exists()) { emit loaded({}, true); return; }
    if (!allowUnlock_) { error_ = "KEYRING_MIGRATION_REQUIRED"; emit loaded({}, false); return; }
    if (!legacy.read(endpoint, key, error_)) { emit loaded({}, false); return; }
    QString existing;
    if (!keyring.lookup(endpoint, existing, found, error_, allowUnlock_)) { emit loaded({}, false); return; }
    if (found) { emit loaded(existing, true); return; }
    if (!keyring.store(endpoint, key, true, error_)) { emit loaded({}, false); return; }
    if (!legacy.remove()) { error_ = "CONFIG_DELETE_FAILED"; emit loaded({}, false); return; }
    emit loaded(key, true);
}
void Credentials::save(const QString &key, const QString &endpoint)
{
    ++revision_;
    Log::write(Log::Level::Debug, "credentials.save.start", {{"key_present", !key.isEmpty()}});
    error_.clear();
    if ((!key.isEmpty() && (!validKey(key) || endpoint.isEmpty())) || endpoint.contains(QChar(0))) {
        error_ = "CONFIG_INVALID"; emit saved(false); return;
    }
    Keyring keyring;
    if (!keyring.available()) { error_ = "KEYRING_UNAVAILABLE"; emit saved(false); return; }
    if (key.isEmpty()) {
        LegacyFile legacy;
        if (!legacy.open(path_) || !legacy.remove()) { error_ = "CONFIG_DELETE_FAILED"; emit saved(false); return; }
        emit saved(keyring.clear(error_)); return;
    }
    LegacyFile legacy;
    if (!legacy.open(path_)) { error_ = "CONFIG_WRITE_FAILED"; emit saved(false); return; }
    QString legacyKey;
    if (legacy.exists() && !legacy.read(endpoint, legacyKey, error_)) { emit saved(false); return; }
    if (!keyring.store(endpoint, key, false, error_)) { emit saved(false); return; }
    if (!legacy.remove()) { error_ = "CONFIG_DELETE_FAILED"; emit saved(false); return; }
    emit saved(true);
}
}
