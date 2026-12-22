#ifndef UPDATE_LOGIC_H
#define UPDATE_LOGIC_H

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>
#include <QUrl>

namespace UpdateLogic {

struct UpdateAsset
{
    QString name;
    QString url;
    QString sha256;
    qint64 size = 0;
    QString kind; // "zip" | "appimage" | "tar.gz"
};

struct UpdateRelease
{
    QString version;
    QString tag;
    QString publishedAt;
    QString releaseUrl;
    QString notesZh;
    QString notesEn;
    QString sha256SumsUrl;
    QStringList extraMirrors;
    QHash<QString, UpdateAsset> assets;
};

struct MirrorCandidate
{
    QString prefix; // Empty string means direct GitHub access.
    QString label;
    QUrl url;
};

// Default repository coordinates.
QString defaultManifestUrl();
QString defaultGitHubApiUrl();
QString defaultReleasesPageUrl();
QStringList defaultChinaMirrors();

// SemVer parsing and comparison (handles leading 'v' and pre-release tags).
QString normalizeVersion(const QString& raw);
int compareVersions(const QString& lhs, const QString& rhs);
bool isNewerVersion(const QString& currentVersion, const QString& candidateVersion);

// Manifest / GitHub API / SHA256SUMS parsers.
bool parseManifestJson(const QByteArray& data, UpdateRelease* out, QString* error = nullptr);
bool parseGitHubReleaseApiJson(const QByteArray& data, UpdateRelease* out, QString* error = nullptr);
QHash<QString, QString> parseSha256Sums(const QByteArray& data);

// Mirror URL construction with deduplication and safe scheme checks.
QString normalizeMirrorPrefix(const QString& prefix);
QUrl applyMirrorPrefix(const QString& targetUrl, const QString& mirrorPrefix);
QString mirrorLabelForPrefix(const QString& mirrorPrefix);
QList<MirrorCandidate> buildCandidateUrls(const QString& targetUrl,
                                          const QString& mirrorMode,
                                          const QString& customMirror,
                                          const QString& preferredMirror = QString(),
                                          const QStringList& extraMirrors = {});

// Integrity verification for downloaded packages.
bool validatePackageHeader(const QString& filePath, const QString& kind, QString* error = nullptr);
QString computeFileSha256(const QString& filePath, QString* error = nullptr);
bool verifyDownloadedPackage(const QString& filePath,
                             const QString& kind,
                             const QString& expectedSha256,
                             qint64 expectedSize = 0,
                             QString* error = nullptr);

// Finds the extracted payload root containing requiredRelativeFile (either at
// stagingDir itself or inside a single top-level directory).
QString locateExtractedPayloadRoot(const QString& stagingDir, const QString& requiredRelativeFile);

// Human-readable size & speed formatting.
QString formatBytes(qint64 bytes);
QString formatSpeed(qint64 bytesPerSec);

} // namespace UpdateLogic

#endif // UPDATE_LOGIC_H
