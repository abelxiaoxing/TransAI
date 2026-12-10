// Windows backend: DPAPI (CryptProtectData). The encrypted blobs are stored
// base64-encoded in secrets.dat beside config.json — the file alone is
// useless without the user's Windows credentials.
// Compiled only on Windows (see CMakeLists.txt).

#include "settings/SecretStore.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <optional>

#include <windows.h>
#include <dpapi.h>

namespace {

QString blobFilePath()
{
    const QString baseDir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    if (baseDir.isEmpty()) {
        return QString();
    }
    QDir dir(baseDir);
    if (!dir.exists()) {
        dir.mkpath(QStringLiteral("."));
    }
    return dir.filePath(QStringLiteral("secrets.dat"));
}

std::optional<QJsonObject> readBlobs(const QString& path)
{
    QFile file(path);
    if (path.isEmpty()) {
        return std::nullopt;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        if (GetFileAttributesW(reinterpret_cast<LPCWSTR>(path.utf16())) == INVALID_FILE_ATTRIBUTES) {
            const DWORD error = GetLastError();
            if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) {
                return QJsonObject{};
            }
        }
        return std::nullopt;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (file.error() != QFileDevice::NoError || !doc.isObject()) {
        return std::nullopt;
    }
    return doc.object();
}

bool writeBlobs(const QString& path, const QJsonObject& blobs)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    file.write(QJsonDocument(blobs).toJson(QJsonDocument::Compact));
    return file.commit();
}

class DpapiSecretStore : public SecretStore
{
public:
    ReadResult read(const QString& key) override
    {
        const auto blobs = readBlobs(blobFilePath());
        if (!blobs) {
            return {Status::Error};
        }
        if (!blobs->contains(key)) {
            return {Status::Absent};
        }
        const QString encoded = blobs->value(key).toString();
        DATA_BLOB input{ 0, nullptr };
        // Non-const QByteArray::data() yields char*; DPAPI does not modify
        // the input despite the non-const signature.
        QByteArray cipher = QByteArray::fromBase64(encoded.toLatin1());
        input.cbData = static_cast<DWORD>(cipher.size());
        input.pbData = reinterpret_cast<BYTE*>(cipher.data());
        DATA_BLOB output{ 0, nullptr };
        if (!CryptUnprotectData(&input, nullptr, nullptr, nullptr, nullptr, 0, &output)) {
            qWarning() << "SecretStore: CryptUnprotectData failed, error" << GetLastError();
            return {Status::Error};
        }
        const QString result = QString::fromUtf8(reinterpret_cast<char*>(output.pbData),
                                                 static_cast<int>(output.cbData));
        LocalFree(output.pbData);
        return {Status::Present, result};
    }

    bool write(const QString& key, const QString& value) override
    {
        QByteArray plain = value.toUtf8();
        DATA_BLOB input{ static_cast<DWORD>(plain.size()),
                         reinterpret_cast<BYTE*>(plain.data()) };
        DATA_BLOB output{ 0, nullptr };
        if (!CryptProtectData(&input, nullptr, nullptr, nullptr, nullptr, 0, &output)) {
            qWarning() << "SecretStore: CryptProtectData failed, error" << GetLastError();
            return false;
        }
        const QByteArray encoded = QByteArray(reinterpret_cast<char*>(output.pbData),
                                              static_cast<int>(output.cbData)).toBase64();
        LocalFree(output.pbData);

        auto blobs = readBlobs(blobFilePath());
        if (!blobs) {
            return false;
        }
        blobs->insert(key, QString::fromLatin1(encoded));
        return writeBlobs(blobFilePath(), *blobs);
    }

    bool remove(const QString& key) override
    {
        auto blobs = readBlobs(blobFilePath());
        if (!blobs) {
            return false;
        }
        if (!blobs->contains(key)) {
            return true;
        }
        blobs->remove(key);
        return writeBlobs(blobFilePath(), *blobs);
    }
};

} // namespace

std::unique_ptr<SecretStore> createPlatformSecretStore()
{
    return std::make_unique<DpapiSecretStore>();
}
