#include "update/UpdateLogic.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QRegularExpression>
#include <QSet>

namespace UpdateLogic {
namespace {
constexpr char kDefaultRepo[] = "abelxiaoxing/TransAI";

struct ParsedVersion
{
    bool valid = false;
    int major = 0;
    int minor = 0;
    int patch = 0;
    QStringList preRelease;
};

ParsedVersion parseVersion(const QString& raw)
{
    ParsedVersion out;
    QString s = raw.trimmed();
    if (s.startsWith(QLatin1Char('v'), Qt::CaseInsensitive)) {
        s.remove(0, 1);
    }
    const qsizetype plusIdx = s.indexOf(QLatin1Char('+'));
    if (plusIdx >= 0) {
        s.truncate(plusIdx);
    }
    QString pre;
    const qsizetype dashIdx = s.indexOf(QLatin1Char('-'));
    if (dashIdx >= 0) {
        pre = s.mid(dashIdx + 1).trimmed();
        s.truncate(dashIdx);
    }
    const QStringList parts = s.split(QLatin1Char('.'));
    if (parts.isEmpty() || parts.size() > 3) {
        return out;
    }
    bool ok0 = false;
    bool ok1 = true;
    bool ok2 = true;
    out.major = parts[0].toInt(&ok0);
    if (parts.size() >= 2) {
        out.minor = parts[1].toInt(&ok1);
    }
    if (parts.size() >= 3) {
        out.patch = parts[2].toInt(&ok2);
    }
    if (!ok0 || !ok1 || !ok2 || out.major < 0 || out.minor < 0 || out.patch < 0) {
        return {};
    }
    if (!pre.isEmpty()) {
        out.preRelease = pre.split(QLatin1Char('.'), Qt::SkipEmptyParts);
    }
    out.valid = true;
    return out;
}

int comparePreReleaseIdentifiers(const QString& a, const QString& b)
{
    bool aNum = false;
    bool bNum = false;
    const qint64 aVal = a.toLongLong(&aNum);
    const qint64 bVal = b.toLongLong(&bNum);
    if (aNum && bNum) {
        return aVal < bVal ? -1 : (aVal > bVal ? 1 : 0);
    }
    if (aNum != bNum) {
        // SemVer 2.0.0: numeric identifiers always have lower precedence.
        return aNum ? -1 : 1;
    }
    const int cmp = QString::compare(a, b, Qt::CaseSensitive);
    return cmp < 0 ? -1 : (cmp > 0 ? 1 : 0);
}

bool isValidSha256Hex(const QString& value)
{
    static const QRegularExpression kHex(QStringLiteral("^[0-9a-fA-F]{64}$"));
    return kHex.match(value).hasMatch();
}

QString inferAssetKeyFromFilename(const QString& name, QString* kindOut)
{
    const QString lower = name.toLower();
    if (lower.endsWith(QStringLiteral("-win64-setup.exe"))
        || (lower.contains(QStringLiteral("win")) && lower.endsWith(QStringLiteral(".exe")))) {
        if (kindOut) *kindOut = QStringLiteral("exe");
        return QStringLiteral("windows-x64");
    }
    if (lower.endsWith(QStringLiteral("-win64.zip")) || (lower.contains(QStringLiteral("win")) && lower.endsWith(QStringLiteral(".zip")))) {
        if (kindOut) *kindOut = QStringLiteral("zip");
        return QStringLiteral("windows-x64");
    }
    if (lower.endsWith(QStringLiteral(".appimage"))) {
        if (kindOut) *kindOut = QStringLiteral("appimage");
        return QStringLiteral("linux-x64-appimage");
    }
    if (lower.contains(QStringLiteral("linux")) && lower.endsWith(QStringLiteral(".tar.gz"))) {
        if (kindOut) *kindOut = QStringLiteral("tar.gz");
        return QStringLiteral("linux-x64-tarball");
    }
    if (lower.contains(QStringLiteral("macos")) && lower.endsWith(QStringLiteral(".zip"))) {
        if (kindOut) *kindOut = QStringLiteral("zip");
        return QStringLiteral("macos-universal");
    }
    return {};
}
} // namespace

QString defaultManifestUrl()
{
    return QStringLiteral("https://github.com/%1/releases/latest/download/latest.json")
        .arg(QLatin1String(kDefaultRepo));
}

QString defaultGitHubApiUrl()
{
    return QStringLiteral("https://api.github.com/repos/%1/releases/latest")
        .arg(QLatin1String(kDefaultRepo));
}

QString defaultReleasesPageUrl()
{
    return QStringLiteral("https://github.com/%1/releases")
        .arg(QLatin1String(kDefaultRepo));
}

QStringList defaultChinaMirrors()
{
    // Verified China-accessible GitHub Release proxy endpoints ordered by
    // measured latency and redirect reliability. The updater falls through
    // each entry automatically and finally tries direct GitHub.
    return {
        QStringLiteral("https://edgeone.gh-proxy.org/"),
        QStringLiteral("https://hk.gh-proxy.org/"),
        QStringLiteral("https://cdn.gh-proxy.org/"),
        QStringLiteral("https://gh-proxy.org/"),
        QStringLiteral("https://ghproxy.net/"),
        QStringLiteral("https://gh-proxy.com/")
    };
}

QString normalizeVersion(const QString& raw)
{
    const ParsedVersion v = parseVersion(raw);
    if (!v.valid) {
        return raw.trimmed();
    }
    QString normalized = QStringLiteral("%1.%2.%3").arg(v.major).arg(v.minor).arg(v.patch);
    if (!v.preRelease.isEmpty()) {
        normalized += QLatin1Char('-') + v.preRelease.join(QLatin1Char('.'));
    }
    return normalized;
}

int compareVersions(const QString& lhs, const QString& rhs)
{
    const ParsedVersion a = parseVersion(lhs);
    const ParsedVersion b = parseVersion(rhs);
    if (!a.valid || !b.valid) {
        return QString::compare(lhs.trimmed(), rhs.trimmed(), Qt::CaseInsensitive);
    }
    if (a.major != b.major) return a.major < b.major ? -1 : 1;
    if (a.minor != b.minor) return a.minor < b.minor ? -1 : 1;
    if (a.patch != b.patch) return a.patch < b.patch ? -1 : 1;

    if (a.preRelease.isEmpty() && b.preRelease.isEmpty()) return 0;
    if (a.preRelease.isEmpty()) return 1;  // 1.0.0 > 1.0.0-rc.1
    if (b.preRelease.isEmpty()) return -1; // 1.0.0-rc.1 < 1.0.0

    const qsizetype count = qMin(a.preRelease.size(), b.preRelease.size());
    for (qsizetype i = 0; i < count; ++i) {
        const int cmp = comparePreReleaseIdentifiers(a.preRelease[i], b.preRelease[i]);
        if (cmp != 0) {
            return cmp;
        }
    }
    if (a.preRelease.size() == b.preRelease.size()) {
        return 0;
    }
    return a.preRelease.size() < b.preRelease.size() ? -1 : 1;
}

bool isNewerVersion(const QString& currentVersion, const QString& candidateVersion)
{
    const ParsedVersion cur = parseVersion(currentVersion);
    const ParsedVersion cand = parseVersion(candidateVersion);
    if (!cur.valid || !cand.valid) {
        return false;
    }
    return compareVersions(candidateVersion, currentVersion) > 0;
}

bool parseManifestJson(const QByteArray& data, UpdateRelease* out, QString* error)
{
    if (!out) {
        return false;
    }
    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(data.trimmed(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error) {
            *error = QStringLiteral("Invalid update manifest format");
        }
        return false;
    }

    const QJsonObject obj = doc.object();
    const QString versionRaw = obj.value(QStringLiteral("version")).toString().trimmed();
    const QString tagRaw = obj.value(QStringLiteral("tag")).toString().trimmed();
    const QString effectiveVersion = !versionRaw.isEmpty() ? versionRaw : tagRaw;
    if (!parseVersion(effectiveVersion).valid) {
        if (error) {
            *error = QStringLiteral("Update manifest does not contain a valid version");
        }
        return false;
    }

    UpdateRelease rel;
    rel.version = normalizeVersion(effectiveVersion);
    rel.tag = !tagRaw.isEmpty() ? tagRaw : (QStringLiteral("v") + rel.version);
    rel.publishedAt = obj.value(QStringLiteral("publishedAt")).toString().trimmed();
    rel.releaseUrl = obj.value(QStringLiteral("releaseUrl")).toString().trimmed();
    if (rel.releaseUrl.isEmpty()) {
        rel.releaseUrl = defaultReleasesPageUrl() + QStringLiteral("/tag/") + rel.tag;
    }
    const QString fallbackNotes = obj.value(QStringLiteral("notes")).toString().trimmed();
    rel.notesZh = obj.value(QStringLiteral("notesZh")).toString().trimmed();
    rel.notesEn = obj.value(QStringLiteral("notesEn")).toString().trimmed();
    if (rel.notesZh.isEmpty()) {
        rel.notesZh = fallbackNotes;
    }
    if (rel.notesEn.isEmpty()) {
        rel.notesEn = fallbackNotes;
    }

    const QJsonArray mirrorsArray = obj.value(QStringLiteral("mirrors")).toArray();
    for (const QJsonValue& value : mirrorsArray) {
        const QString normalized = normalizeMirrorPrefix(value.toString());
        if (!normalized.isEmpty()) {
            rel.extraMirrors.append(normalized);
        }
    }

    const QJsonObject assetsObj = obj.value(QStringLiteral("assets")).toObject();
    for (auto it = assetsObj.constBegin(); it != assetsObj.constEnd(); ++it) {
        if (!it.value().isObject()) {
            continue;
        }
        const QJsonObject item = it.value().toObject();
        UpdateAsset asset;
        asset.name = item.value(QStringLiteral("name")).toString().trimmed();
        asset.url = item.value(QStringLiteral("url")).toString().trimmed();
        asset.sha256 = item.value(QStringLiteral("sha256")).toString().trimmed().toLower();
        asset.size = static_cast<qint64>(item.value(QStringLiteral("size")).toDouble(0));
        asset.kind = item.value(QStringLiteral("kind")).toString().trimmed().toLower();
        if (asset.kind.isEmpty() && !asset.name.isEmpty()) {
            inferAssetKeyFromFilename(asset.name, &asset.kind);
        }
        if (!asset.url.isEmpty()) {
            rel.assets.insert(it.key(), asset);
        }
    }

    *out = rel;
    return true;
}

bool parseGitHubReleaseApiJson(const QByteArray& data, UpdateRelease* out, QString* error)
{
    if (!out) {
        return false;
    }
    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(data.trimmed(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error) {
            *error = QStringLiteral("Invalid GitHub release payload");
        }
        return false;
    }
    const QJsonObject obj = doc.object();
    const QString tag = obj.value(QStringLiteral("tag_name")).toString().trimmed();
    if (!parseVersion(tag).valid) {
        if (error) {
            *error = QStringLiteral("Release tag is missing or invalid");
        }
        return false;
    }

    UpdateRelease rel;
    rel.tag = tag;
    rel.version = normalizeVersion(tag);
    rel.publishedAt = obj.value(QStringLiteral("published_at")).toString().trimmed();
    rel.releaseUrl = obj.value(QStringLiteral("html_url")).toString().trimmed();
    if (rel.releaseUrl.isEmpty()) {
        rel.releaseUrl = defaultReleasesPageUrl() + QStringLiteral("/tag/") + rel.tag;
    }
    const QString body = obj.value(QStringLiteral("body")).toString().trimmed();
    rel.notesZh = body;
    rel.notesEn = body;

    const QJsonArray assets = obj.value(QStringLiteral("assets")).toArray();
    for (const QJsonValue& val : assets) {
        if (!val.isObject()) {
            continue;
        }
        const QJsonObject item = val.toObject();
        const QString name = item.value(QStringLiteral("name")).toString().trimmed();
        const QString downloadUrl = item.value(QStringLiteral("browser_download_url")).toString().trimmed();
        if (name.isEmpty() || downloadUrl.isEmpty()) {
            continue;
        }
        if (name.compare(QStringLiteral("SHA256SUMS.txt"), Qt::CaseInsensitive) == 0) {
            rel.sha256SumsUrl = downloadUrl;
            continue;
        }
        QString kind;
        const QString key = inferAssetKeyFromFilename(name, &kind);
        if (key.isEmpty()) {
            continue;
        }
        UpdateAsset asset;
        asset.name = name;
        asset.url = downloadUrl;
        asset.size = static_cast<qint64>(item.value(QStringLiteral("size")).toDouble(0));
        asset.kind = kind;
        // Prefer the Windows .exe installer over a .zip archive when both exist.
        if (rel.assets.contains(key) && rel.assets.value(key).kind == QLatin1String("exe")
            && asset.kind != QLatin1String("exe")) {
            continue;
        }
        rel.assets.insert(key, asset);
    }

    *out = rel;
    return true;
}

QHash<QString, QString> parseSha256Sums(const QByteArray& data)
{
    QHash<QString, QString> result;
    const QString text = QString::fromUtf8(data);
    const QStringList lines = text.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    static const QRegularExpression kLine(QStringLiteral(R"(^\s*([0-9a-fA-F]{64})\s+\*?(.+?)\s*$)"));
    for (const QString& line : lines) {
        const auto match = kLine.match(line);
        if (match.hasMatch()) {
            const QString digest = match.captured(1).toLower();
            const QString filename = QFileInfo(match.captured(2).trimmed()).fileName();
            if (!filename.isEmpty()) {
                result.insert(filename, digest);
            }
        }
    }
    return result;
}

QString normalizeMirrorPrefix(const QString& prefix)
{
    QString trimmed = prefix.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }
    const QUrl parsed(trimmed);
    if (!parsed.isValid() || parsed.host().isEmpty()
        || (parsed.scheme() != QLatin1String("https") && parsed.scheme() != QLatin1String("http"))) {
        return {};
    }
    if (!trimmed.contains(QStringLiteral("{url}")) && !trimmed.endsWith(QLatin1Char('/'))) {
        trimmed.append(QLatin1Char('/'));
    }
    return trimmed;
}

QUrl applyMirrorPrefix(const QString& targetUrl, const QString& mirrorPrefix)
{
    const QString target = targetUrl.trimmed();
    if (target.isEmpty()) {
        return {};
    }
    if (mirrorPrefix.trimmed().isEmpty()) {
        return QUrl(target);
    }
    const QString norm = normalizeMirrorPrefix(mirrorPrefix);
    if (norm.isEmpty()) {
        return {};
    }
    QString combined = norm;
    if (combined.contains(QStringLiteral("{url}"))) {
        combined.replace(QStringLiteral("{url}"), target);
    } else {
        combined += target;
    }
    return QUrl(combined);
}

QString mirrorLabelForPrefix(const QString& mirrorPrefix)
{
    if (mirrorPrefix.trimmed().isEmpty()) {
        return QStringLiteral("GitHub");
    }
    const QUrl url(mirrorPrefix.trimmed());
    if (url.isValid() && !url.host().isEmpty()) {
        return url.host();
    }
    return mirrorPrefix.trimmed();
}

QList<MirrorCandidate> buildCandidateUrls(const QString& targetUrl,
                                          const QString& mirrorMode,
                                          const QString& customMirror,
                                          const QString& preferredMirror,
                                          const QStringList& extraMirrors)
{
    QList<MirrorCandidate> result;
    QSet<QString> seen;
    const auto addPrefix = [&](const QString& rawPrefix, const QString& overrideLabel = QString()) {
        const QString prefix = rawPrefix.trimmed().isEmpty() ? QString() : normalizeMirrorPrefix(rawPrefix);
        if (!rawPrefix.trimmed().isEmpty() && prefix.isEmpty()) {
            return;
        }
        if (seen.contains(prefix)) {
            return;
        }
        const QUrl url = applyMirrorPrefix(targetUrl, prefix);
        if (!url.isValid() || (url.scheme() != QLatin1String("https") && url.scheme() != QLatin1String("http"))) {
            return;
        }
        seen.insert(prefix);
        result.append({
            prefix,
            overrideLabel.isEmpty() ? mirrorLabelForPrefix(prefix) : overrideLabel,
            url
        });
    };

    const QString mode = mirrorMode.trimmed().toLower();
    if (mode == QLatin1String("direct")) {
        addPrefix(QString());
        return result;
    }
    if (mode == QLatin1String("custom")) {
        const QString normCustom = normalizeMirrorPrefix(customMirror);
        if (!normCustom.isEmpty()) {
            addPrefix(normCustom);
        }
        addPrefix(QString());
        return result;
    }

    // "auto" mode: prefer last known healthy mirror, then manifest extras,
    // then built-in China-accessible proxies, and finally direct GitHub.
    const QString normPref = normalizeMirrorPrefix(preferredMirror);
    if (!normPref.isEmpty()) {
        addPrefix(normPref);
    }
    for (const QString& mirror : extraMirrors) {
        addPrefix(mirror);
    }
    for (const QString& mirror : defaultChinaMirrors()) {
        addPrefix(mirror);
    }
    addPrefix(QString());
    return result;
}

bool validatePackageHeader(const QString& filePath, const QString& kind, QString* error)
{
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) {
            *error = QStringLiteral("Could not open downloaded update package");
        }
        return false;
    }
    const QByteArray head = file.read(4);
    const QString lowerKind = kind.trimmed().toLower();
    if (lowerKind == QLatin1String("exe")) {
        if (head.size() < 2 || head[0] != 'M' || head[1] != 'Z') {
            if (error) {
                *error = QStringLiteral("Downloaded file is not a valid Windows installer");
            }
            return false;
        }
    } else if (lowerKind == QLatin1String("zip")) {
        if (head.size() < 4 || head[0] != 'P' || head[1] != 'K' || head[2] != '\x03' || head[3] != '\x04') {
            if (error) {
                *error = QStringLiteral("Downloaded file is not a valid ZIP archive");
            }
            return false;
        }
    } else if (lowerKind == QLatin1String("appimage")) {
        if (head.size() < 4 || head[0] != '\x7f' || head[1] != 'E' || head[2] != 'L' || head[3] != 'F') {
            if (error) {
                *error = QStringLiteral("Downloaded file is not a valid AppImage binary");
            }
            return false;
        }
    } else if (lowerKind == QLatin1String("tar.gz")) {
        if (head.size() < 2 || static_cast<unsigned char>(head[0]) != 0x1fu
            || static_cast<unsigned char>(head[1]) != 0x8bu) {
            if (error) {
                *error = QStringLiteral("Downloaded file is not a valid tar.gz archive");
            }
            return false;
        }
    }
    return true;
}

QString computeFileSha256(const QString& filePath, QString* error)
{
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) {
            *error = QStringLiteral("Could not read file for checksum verification");
        }
        return {};
    }
    QCryptographicHash hash(QCryptographicHash::Sha256);
    QByteArray buffer(64 * 1024, Qt::Uninitialized);
    while (!file.atEnd()) {
        const qint64 n = file.read(buffer.data(), buffer.size());
        if (n < 0) {
            if (error) {
                *error = QStringLiteral("Failed while reading downloaded file");
            }
            return {};
        }
        if (n > 0) {
            hash.addData(QByteArrayView(buffer.constData(), n));
        }
    }
    return QString::fromLatin1(hash.result().toHex());
}

bool verifyDownloadedPackage(const QString& filePath,
                             const QString& kind,
                             const QString& expectedSha256,
                             qint64 expectedSize,
                             QString* error)
{
    const QFileInfo info(filePath);
    if (!info.exists() || !info.isFile() || info.size() <= 0) {
        if (error) {
            *error = QStringLiteral("Downloaded update file is missing or empty");
        }
        return false;
    }
    if (expectedSize > 0 && info.size() != expectedSize) {
        if (error) {
            *error = QStringLiteral("Downloaded file size does not match release metadata");
        }
        return false;
    }
    if (!validatePackageHeader(filePath, kind, error)) {
        return false;
    }
    const QString expected = expectedSha256.trimmed().toLower();
    if (!isValidSha256Hex(expected)) {
        if (error) {
            *error = QStringLiteral("Release metadata is missing a valid SHA-256 checksum");
        }
        return false;
    }
    const QString actual = computeFileSha256(filePath, error);
    if (actual.isEmpty()) {
        return false;
    }
    if (actual != expected) {
        if (error) {
            *error = QStringLiteral("Downloaded file checksum verification failed");
        }
        return false;
    }
    return true;
}

QString locateExtractedPayloadRoot(const QString& stagingDir, const QString& requiredRelativeFile)
{
    const QDir root(stagingDir);
    if (!root.exists() || requiredRelativeFile.trimmed().isEmpty()) {
        return {};
    }
    if (QFileInfo::exists(root.filePath(requiredRelativeFile))) {
        return root.absolutePath();
    }
    const QFileInfoList subdirs = root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QFileInfo& sub : subdirs) {
        const QDir candidate(sub.absoluteFilePath());
        if (QFileInfo::exists(candidate.filePath(requiredRelativeFile))) {
            return candidate.absolutePath();
        }
    }
    return {};
}

QString formatBytes(qint64 bytes)
{
    if (bytes <= 0) {
        return QStringLiteral("0 B");
    }
    const double kb = 1024.0;
    const double mb = kb * 1024.0;
    if (bytes >= mb) {
        return QString::number(bytes / mb, 'f', 1) + QStringLiteral(" MB");
    }
    if (bytes >= kb) {
        return QString::number(bytes / kb, 'f', 0) + QStringLiteral(" KB");
    }
    return QString::number(bytes) + QStringLiteral(" B");
}

QString formatSpeed(qint64 bytesPerSec)
{
    if (bytesPerSec <= 0) {
        return {};
    }
    return formatBytes(bytesPerSec) + QStringLiteral("/s");
}

} // namespace UpdateLogic
