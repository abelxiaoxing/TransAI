#ifndef UPDATE_SERVICE_H
#define UPDATE_SERVICE_H

#include <QElapsedTimer>
#include <QFile>
#include <QList>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QString>

#include <memory>

#include "update/UpdateLogic.h"

class QNetworkReply;
class Setting;

// End-to-end auto-update coordinator:
//  - Silent startup checks and manual checks with China-friendly mirror fallback
//  - Streaming download with live progress/speed and automatic mirror failover
//  - Strict package header + SHA-256 verification before any installation step
//  - Unattended in-place replacement + restart on Windows (zip) and Linux
//    (AppImage or extracted tarball)
class UpdateService : public QObject
{
    Q_OBJECT

    Q_PROPERTY(QString currentVersion READ currentVersion CONSTANT)
    Q_PROPERTY(int state READ stateInt NOTIFY stateChanged)
    Q_PROPERTY(bool busy READ isBusy NOTIFY stateChanged)
    Q_PROPERTY(bool downloadingOrInstalling READ isDownloadingOrInstalling NOTIFY stateChanged)
    Q_PROPERTY(bool updateAvailable READ isUpdateAvailable NOTIFY releaseInfoChanged)
    Q_PROPERTY(QString latestVersion READ latestVersion NOTIFY releaseInfoChanged)
    Q_PROPERTY(QString latestTag READ latestTag NOTIFY releaseInfoChanged)
    Q_PROPERTY(QString releaseNotes READ releaseNotes NOTIFY releaseInfoChanged)
    Q_PROPERTY(QString releaseUrl READ releaseUrl NOTIFY releaseInfoChanged)
    Q_PROPERTY(qint64 packageSize READ packageSize NOTIFY releaseInfoChanged)
    Q_PROPERTY(QString packageSizeText READ packageSizeText NOTIFY releaseInfoChanged)
    Q_PROPERTY(double downloadProgress READ downloadProgress NOTIFY progressChanged)
    Q_PROPERTY(qint64 downloadedBytes READ downloadedBytes NOTIFY progressChanged)
    Q_PROPERTY(qint64 totalBytes READ totalBytes NOTIFY progressChanged)
    Q_PROPERTY(QString downloadedText READ downloadedText NOTIFY progressChanged)
    Q_PROPERTY(QString downloadSpeedText READ downloadSpeedText NOTIFY progressChanged)
    Q_PROPERTY(QString activeMirrorLabel READ activeMirrorLabel NOTIFY progressChanged)
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY errorMessageChanged)
    Q_PROPERTY(bool canSelfUpdate READ canSelfUpdate CONSTANT)
    Q_PROPERTY(bool supportedOnPlatform READ isSupportedOnPlatform CONSTANT)

public:
    enum State {
        Idle = 0,
        Checking,
        UpToDate,
        UpdateAvailable,
        Downloading,
        Verifying,
        Installing,
        Error
    };
    Q_ENUM(State)

    explicit UpdateService(Setting* setting, QObject* parent = nullptr);
    ~UpdateService() override;

    QString currentVersion() const;
    State state() const { return m_state; }
    int stateInt() const { return static_cast<int>(m_state); }
    bool isBusy() const;
    bool isDownloadingOrInstalling() const;
    bool isUpdateAvailable() const { return m_updateAvailable; }
    QString latestVersion() const { return m_release.version; }
    QString latestTag() const { return m_release.tag; }
    QString releaseNotes() const;
    QString releaseUrl() const;
    qint64 packageSize() const { return m_selectedAsset.size; }
    QString packageSizeText() const { return UpdateLogic::formatBytes(m_selectedAsset.size); }
    double downloadProgress() const { return m_downloadProgress; }
    qint64 downloadedBytes() const { return m_downloadedBytes; }
    qint64 totalBytes() const { return m_totalBytes; }
    QString downloadedText() const;
    QString downloadSpeedText() const { return m_downloadSpeedText; }
    QString activeMirrorLabel() const { return m_activeMirrorLabel; }
    QString errorMessage() const { return m_errorMessage; }
    bool canSelfUpdate() const { return m_canSelfUpdate; }
    bool isSupportedOnPlatform() const { return !m_platformAssetKey.isEmpty(); }

    Q_INVOKABLE void checkForUpdates(bool silent = false);
    Q_INVOKABLE void checkForUpdatesFromTray();
    Q_INVOKABLE void startUpdate();
    Q_INVOKABLE void cancelUpdate();
    Q_INVOKABLE void skipCurrentUpdate();
    Q_INVOKABLE void openReleasePage() const;

    // Test seams (not exposed to QML).
    void setManifestUrlOverride(const QString& url) { m_manifestUrlOverride = url; }
    void setGitHubApiUrlOverride(const QString& url) { m_apiUrlOverride = url; }
    void setCurrentVersionOverride(const QString& version) { m_versionOverride = version; }
    void setPlatformAssetKeyOverride(const QString& key) { m_platformAssetKey = key; }
    void setInstallTargetOverride(const QString& path, bool canWrite)
    {
        m_installTarget = path;
        m_canSelfUpdate = canWrite;
    }
    void setSkipRestartForTesting(bool skip) { m_skipRestartForTesting = skip; }
    QString lastVerifiedPackagePath() const { return m_lastVerifiedPackagePath; }

signals:
    void stateChanged();
    void releaseInfoChanged();
    void progressChanged();
    void errorMessageChanged();
    // Emitted after a silent startup check discovers a non-skipped newer version.
    void autoUpdatePromptRequested();
    // Emitted after a manual tray check finishes: status is "update-available",
    // "up-to-date", or "error". Manual tray checks ignore skippedUpdateVersion.
    void trayCheckFinished(const QString& status, const QString& detail);
    // Emitted once the detached updater has been spawned and the app should
    // flush settings, release its single-instance lock, and quit.
    void readyToRestartForUpdate();
    // Test/diagnostic signal emitted when package download + SHA-256 verification succeeds.
    void packageVerified(const QString& filePath);

private:
    void detectInstallEnvironment();
    static bool isDirectoryWritable(const QString& dirPath);
    QString updateWorkDir() const;

    void setState(State next);
    void setError(const QString& message);
    void clearActiveReply();

    // Check phase
    void startUpdateCheck(bool silent, bool fromTray);
    void tryNextManifestCandidate();
    void handleManifestFinished(QNetworkReply* reply, const UpdateLogic::MirrorCandidate& candidate, int generation);
    void startGitHubApiFallback(int generation);
    void tryNextApiCandidate(int generation);
    void handleApiFinished(QNetworkReply* reply, const UpdateLogic::MirrorCandidate& candidate, int generation);
    void fetchSha256SumsForApiRelease(int generation);
    void tryNextChecksumCandidate(int generation);
    void finalizeReleaseCheck(const UpdateLogic::UpdateRelease& release);

    // Download + verify + install phase
    void tryNextDownloadCandidate();
    void handleDownloadReadyRead(QNetworkReply* reply, int generation);
    void handleDownloadProgress(qint64 received, qint64 total, int generation);
    void handleDownloadFinished(QNetworkReply* reply, const UpdateLogic::MirrorCandidate& candidate, int generation);
    void beginPackageVerification(const QString& filePath, int generation);
    void beginInstallAndRestart(const QString& packagePath, int generation);
    bool launchPlatformUpdater(const QString& packagePath, QString* error);

    Setting* m_setting = nullptr;
    QNetworkAccessManager m_nam;
    QPointer<QNetworkReply> m_activeReply;
    std::unique_ptr<QFile> m_downloadFile;

    State m_state = Idle;
    bool m_silentCheck = false;
    bool m_trayCheck = false;
    bool m_updateAvailable = false;
    bool m_canSelfUpdate = false;
    bool m_skipRestartForTesting = false;
    int m_operationGeneration = 0;

    QString m_platformAssetKey; // "windows-x64" | "linux-x64-appimage" | "linux-x64-tarball"
    QString m_installTarget;    // Install dir (Windows / Linux tarball) or AppImage file path
    QString m_manifestUrlOverride;
    QString m_apiUrlOverride;
    QString m_versionOverride;

    UpdateLogic::UpdateRelease m_release;
    UpdateLogic::UpdateAsset m_selectedAsset;
    QString m_preferredMirror;

    QList<UpdateLogic::MirrorCandidate> m_candidates;
    int m_candidateIndex = 0;
    QString m_attemptError;
    QString m_lastCandidateError;

    double m_downloadProgress = 0.0;
    qint64 m_downloadedBytes = 0;
    qint64 m_totalBytes = 0;
    qint64 m_speedWindowBytes = 0;
    QElapsedTimer m_speedTimer;
    QString m_downloadSpeedText;
    QString m_activeMirrorLabel;
    QString m_errorMessage;
    QString m_downloadPartPath;
    QString m_lastVerifiedPackagePath;
};

#endif // UPDATE_SERVICE_H
