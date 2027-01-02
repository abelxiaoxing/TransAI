#include "update/UpdateService.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QMetaObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>
#include <QtConcurrent/QtConcurrentRun>

#include "settings/Setting.h"

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {
constexpr int kManifestTransferTimeoutMs = 7000;
constexpr int kDownloadTransferTimeoutMs = 15000;
constexpr int kSpeedSampleWindowMs = 350;

QString updateNetworkErrorMessage(QNetworkReply::NetworkError error)
{
    switch (error) {
    case QNetworkReply::TimeoutError:
    case QNetworkReply::OperationCanceledError:
        return QStringLiteral("Connection to the update mirror timed out");
    case QNetworkReply::ProxyConnectionRefusedError:
    case QNetworkReply::ProxyConnectionClosedError:
    case QNetworkReply::ProxyNotFoundError:
    case QNetworkReply::ProxyTimeoutError:
    case QNetworkReply::ProxyAuthenticationRequiredError:
    case QNetworkReply::UnknownProxyError:
        return QStringLiteral("Proxy error: could not reach the update server");
    case QNetworkReply::HostNotFoundError:
    case QNetworkReply::ConnectionRefusedError:
    case QNetworkReply::RemoteHostClosedError:
    case QNetworkReply::NetworkSessionFailedError:
    case QNetworkReply::TemporaryNetworkFailureError:
    case QNetworkReply::SslHandshakeFailedError:
        return QStringLiteral("Network error: could not reach the update server");
    default:
        return QStringLiteral("Could not reach the update server");
    }
}

QNetworkRequest makeUpdateRequest(const QUrl& url, int timeoutMs, const QByteArray& acceptHeader = {})
{
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("TransAI/%1").arg(QCoreApplication::applicationVersion()));
    if (!acceptHeader.isEmpty()) {
        request.setRawHeader("Accept", acceptHeader);
    }
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setMaximumRedirectsAllowed(8);
    request.setTransferTimeout(timeoutMs);
    return request;
}

bool isHtmlContentType(const QNetworkReply* reply)
{
    if (!reply) {
        return false;
    }
    const QString ct = reply->header(QNetworkRequest::ContentTypeHeader).toString().toLower();
    return ct.contains(QStringLiteral("text/html"));
}

#ifdef Q_OS_WIN
QString escapeCmdPath(const QString& path)
{
    // cmd.exe expands `%` inside double quotes; double any literal `%`.
    QString native = QDir::toNativeSeparators(QDir::cleanPath(path));
    native.replace(QLatin1Char('%'), QStringLiteral("%%"));
    return native;
}

bool extractZipWindows(const QString& zipPath, const QString& stagingDir, QString* error)
{
    QDir().mkpath(stagingDir);
    // Windows 10 1803+ / Windows 11 ships BSD tar.exe which natively handles .zip.
    {
        QProcess tar;
        tar.start(QStringLiteral("tar.exe"), {QStringLiteral("-xf"), zipPath, QStringLiteral("-C"), stagingDir});
        if (tar.waitForStarted(5000) && tar.waitForFinished(120000)
            && tar.exitStatus() == QProcess::NormalExit && tar.exitCode() == 0) {
            return true;
        }
    }
    // Fallback to built-in PowerShell Expand-Archive.
    const auto escapePsSingle = [](QString s) {
        s.replace(QLatin1Char('\''), QStringLiteral("''"));
        return s;
    };
    const QString script = QStringLiteral(
        "$ErrorActionPreference = 'Stop'; "
        "Expand-Archive -LiteralPath '%1' -DestinationPath '%2' -Force")
        .arg(escapePsSingle(QDir::toNativeSeparators(zipPath)),
             escapePsSingle(QDir::toNativeSeparators(stagingDir)));
    QProcess ps;
    ps.start(QStringLiteral("powershell.exe"),
             {QStringLiteral("-NoProfile"), QStringLiteral("-NonInteractive"),
              QStringLiteral("-WindowStyle"), QStringLiteral("Hidden"),
              QStringLiteral("-Command"), script});
    if (ps.waitForStarted(5000) && ps.waitForFinished(180000)
        && ps.exitStatus() == QProcess::NormalExit && ps.exitCode() == 0) {
        return true;
    }
    if (error) {
        *error = QStringLiteral("Failed to extract the downloaded update package");
    }
    return false;
}

bool spawnHiddenCmdScript(const QString& scriptPath, QString* error)
{
    const QString nativeScript = QDir::toNativeSeparators(scriptPath);
    QString cmdLine = QStringLiteral("cmd.exe /c \"%1\"").arg(nativeScript);
    std::wstring mutableCmd = cmdLine.toStdWString();
    mutableCmd.push_back(L'\0');

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};

    const DWORD flags = CREATE_NO_WINDOW | DETACHED_PROCESS | CREATE_NEW_PROCESS_GROUP;
    const BOOL ok = CreateProcessW(
        nullptr,
        mutableCmd.data(),
        nullptr,
        nullptr,
        FALSE,
        flags,
        nullptr,
        nullptr,
        &si,
        &pi);
    if (!ok) {
        if (error) {
            *error = QStringLiteral("Could not launch the updater helper process");
        }
        return false;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}
#endif

#ifdef Q_OS_LINUX
bool extractTarGzLinux(const QString& tarballPath, const QString& stagingDir, QString* error)
{
    QDir().mkpath(stagingDir);
    QProcess tar;
    tar.start(QStringLiteral("tar"), {QStringLiteral("-xzf"), tarballPath, QStringLiteral("-C"), stagingDir});
    if (tar.waitForStarted(5000) && tar.waitForFinished(120000)
        && tar.exitStatus() == QProcess::NormalExit && tar.exitCode() == 0) {
        return true;
    }
    if (error) {
        *error = QStringLiteral("Failed to extract the downloaded update package");
    }
    return false;
}
#endif
} // namespace

UpdateService::UpdateService(Setting* setting, QObject* parent)
    : QObject(parent)
    , m_setting(setting)
{
    detectInstallEnvironment();
    if (m_setting) {
        connect(m_setting, &Setting::displayLanguageChanged, this, &UpdateService::releaseInfoChanged);
    }
}

UpdateService::~UpdateService()
{
    cancelUpdate();
}

QString UpdateService::currentVersion() const
{
    if (!m_versionOverride.isEmpty()) {
        return UpdateLogic::normalizeVersion(m_versionOverride);
    }
    const QString appVer = QCoreApplication::applicationVersion().trimmed();
    if (!appVer.isEmpty() && appVer != QLatin1String("NOT FOUND")) {
        return UpdateLogic::normalizeVersion(appVer);
    }
    return QStringLiteral("1.0.0");
}

bool UpdateService::isBusy() const
{
    return m_state == Checking || m_state == Downloading || m_state == Verifying || m_state == Installing;
}

bool UpdateService::isDownloadingOrInstalling() const
{
    return m_state == Downloading || m_state == Verifying || m_state == Installing;
}

QString UpdateService::releaseNotes() const
{
    const bool zh = m_setting && m_setting->displayLanguage() == QLatin1String("zh-CN");
    if (zh && !m_release.notesZh.isEmpty()) {
        return m_release.notesZh;
    }
    if (!m_release.notesEn.isEmpty()) {
        return m_release.notesEn;
    }
    return m_release.notesZh;
}

QString UpdateService::releaseUrl() const
{
    return m_release.releaseUrl.isEmpty() ? UpdateLogic::defaultReleasesPageUrl() : m_release.releaseUrl;
}

QString UpdateService::downloadedText() const
{
    if (m_totalBytes > 0) {
        return QStringLiteral("%1 / %2")
            .arg(UpdateLogic::formatBytes(m_downloadedBytes), UpdateLogic::formatBytes(m_totalBytes));
    }
    if (m_downloadedBytes > 0) {
        return UpdateLogic::formatBytes(m_downloadedBytes);
    }
    return {};
}

bool UpdateService::isDirectoryWritable(const QString& dirPath)
{
    if (dirPath.trimmed().isEmpty()) {
        return false;
    }
    const QDir dir(dirPath);
    if (!dir.exists()) {
        return false;
    }
    const QString probe = dir.filePath(
        QStringLiteral(".transai-write-probe-%1").arg(QUuid::createUuid().toString(QUuid::Id128)));
    QFile f(probe);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    f.close();
    QFile::remove(probe);
    return true;
}

void UpdateService::detectInstallEnvironment()
{
#ifdef Q_OS_WIN
    m_platformAssetKey = QStringLiteral("windows-x64");
    m_installTarget = QCoreApplication::applicationDirPath();
    m_canSelfUpdate = isDirectoryWritable(m_installTarget);
#elif defined(Q_OS_LINUX)
    const QString appImage = qEnvironmentVariable("APPIMAGE").trimmed();
    if (!appImage.isEmpty() && QFileInfo::exists(appImage)) {
        m_platformAssetKey = QStringLiteral("linux-x64-appimage");
        m_installTarget = QDir::cleanPath(appImage);
        m_canSelfUpdate = isDirectoryWritable(QFileInfo(m_installTarget).absolutePath());
    } else {
        m_platformAssetKey = QStringLiteral("linux-x64-tarball");
        QDir appDir(QCoreApplication::applicationDirPath());
        if (appDir.dirName() == QLatin1String("bin") && appDir.cdUp()) {
            m_installTarget = appDir.absolutePath();
        } else {
            m_installTarget = QCoreApplication::applicationDirPath();
        }
        m_canSelfUpdate = isDirectoryWritable(m_installTarget);
    }
#else
    m_platformAssetKey.clear();
    m_installTarget.clear();
    m_canSelfUpdate = false;
#endif
}

QString UpdateService::updateWorkDir() const
{
    QString base = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    if (base.isEmpty()) {
        base = QDir::tempPath();
    }
    const QString dirPath = QDir(base).filePath(QStringLiteral("update"));
    QDir().mkpath(dirPath);
    return dirPath;
}

void UpdateService::setState(State next)
{
    if (m_state == next) {
        return;
    }
    m_state = next;
    emit stateChanged();
}

void UpdateService::setError(const QString& message)
{
    if (m_errorMessage != message) {
        m_errorMessage = message;
        emit errorMessageChanged();
    }
}

void UpdateService::clearActiveReply()
{
    if (m_activeReply) {
        QNetworkReply* reply = m_activeReply;
        m_activeReply.clear();
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
    if (m_downloadFile) {
        m_downloadFile->close();
        m_downloadFile.reset();
    }
}

void UpdateService::checkForUpdates(bool silent)
{
    startUpdateCheck(silent, false);
}

void UpdateService::checkForUpdatesFromTray()
{
    startUpdateCheck(false, true);
}

void UpdateService::startUpdateCheck(bool silent, bool fromTray)
{
    if (isDownloadingOrInstalling()) {
        return;
    }
    clearActiveReply();
    ++m_operationGeneration;
    m_silentCheck = silent;
    m_trayCheck = fromTray;
    setError(QString());
    m_lastCandidateError.clear();
    setState(Checking);

    const QString mirrorMode = m_setting ? m_setting->updateMirrorMode() : QStringLiteral("auto");
    const QString customMirror = m_setting ? m_setting->updateCustomMirror() : QString();
    const QString manifestUrl = m_manifestUrlOverride.isEmpty()
        ? UpdateLogic::defaultManifestUrl()
        : m_manifestUrlOverride;

    m_candidates = UpdateLogic::buildCandidateUrls(manifestUrl, mirrorMode, customMirror, m_preferredMirror);
    m_candidateIndex = 0;

    if (m_candidates.isEmpty()) {
        if (!m_silentCheck) {
            const QString msg = QStringLiteral("Could not check for updates: no valid download source configured");
            setError(msg);
            setState(Error);
            if (m_trayCheck) {
                emit trayCheckFinished(QStringLiteral("error"), msg);
            }
        } else {
            setState(Idle);
        }
        return;
    }
    tryNextManifestCandidate();
}

void UpdateService::tryNextManifestCandidate()
{
    const int gen = m_operationGeneration;
    if (m_candidateIndex >= m_candidates.size()) {
        startGitHubApiFallback(gen);
        return;
    }
    const UpdateLogic::MirrorCandidate candidate = m_candidates.at(m_candidateIndex++);
    m_activeMirrorLabel = candidate.label;
    emit progressChanged();

    QNetworkReply* reply = m_nam.get(
        makeUpdateRequest(candidate.url, kManifestTransferTimeoutMs, QByteArrayLiteral("application/json")));
    m_activeReply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, candidate, gen]() {
        handleManifestFinished(reply, candidate, gen);
    });
}

void UpdateService::handleManifestFinished(QNetworkReply* reply,
                                           const UpdateLogic::MirrorCandidate& candidate,
                                           int generation)
{
    if (generation != m_operationGeneration) {
        reply->deleteLater();
        return;
    }
    m_activeReply.clear();
    const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QNetworkReply::NetworkError netErr = reply->error();
    const QByteArray payload = reply->readAll();
    reply->deleteLater();

    if (netErr == QNetworkReply::NoError && statusCode >= 200 && statusCode < 300) {
        UpdateLogic::UpdateRelease release;
        QString parseErr;
        if (UpdateLogic::parseManifestJson(payload, &release, &parseErr)) {
            if (!candidate.prefix.isEmpty()) {
                m_preferredMirror = candidate.prefix;
            }
            finalizeReleaseCheck(release);
            return;
        }
        m_lastCandidateError = parseErr;
    } else if (netErr != QNetworkReply::NoError) {
        m_lastCandidateError = updateNetworkErrorMessage(netErr);
    } else {
        m_lastCandidateError = QStringLiteral("Update server returned HTTP %1").arg(statusCode);
    }

    tryNextManifestCandidate();
}

void UpdateService::startGitHubApiFallback(int generation)
{
    if (generation != m_operationGeneration) {
        return;
    }
    const QString apiUrl = m_apiUrlOverride.isEmpty()
        ? UpdateLogic::defaultGitHubApiUrl()
        : m_apiUrlOverride;
    m_candidates.clear();
    m_candidates.append({QString(), QStringLiteral("GitHub API"), QUrl(apiUrl)});
    m_candidateIndex = 0;
    tryNextApiCandidate(generation);
}

void UpdateService::tryNextApiCandidate(int generation)
{
    if (generation != m_operationGeneration) {
        return;
    }
    if (m_candidateIndex >= m_candidates.size()) {
        if (!m_silentCheck) {
            const QString msg = m_lastCandidateError.isEmpty()
                ? QStringLiteral("Could not check for updates right now. Please try again later.")
                : m_lastCandidateError;
            setError(msg);
            setState(Error);
            if (m_trayCheck) {
                emit trayCheckFinished(QStringLiteral("error"), msg);
            }
        } else {
            setState(Idle);
        }
        return;
    }
    const UpdateLogic::MirrorCandidate candidate = m_candidates.at(m_candidateIndex++);
    QNetworkReply* reply = m_nam.get(makeUpdateRequest(
        candidate.url, kManifestTransferTimeoutMs, QByteArrayLiteral("application/vnd.github+json")));
    m_activeReply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, candidate, generation]() {
        handleApiFinished(reply, candidate, generation);
    });
}

void UpdateService::handleApiFinished(QNetworkReply* reply,
                                      const UpdateLogic::MirrorCandidate& candidate,
                                      int generation)
{
    Q_UNUSED(candidate);
    if (generation != m_operationGeneration) {
        reply->deleteLater();
        return;
    }
    m_activeReply.clear();
    const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QNetworkReply::NetworkError netErr = reply->error();
    const QByteArray payload = reply->readAll();
    reply->deleteLater();

    if (netErr == QNetworkReply::NoError && statusCode >= 200 && statusCode < 300) {
        UpdateLogic::UpdateRelease release;
        QString parseErr;
        if (UpdateLogic::parseGitHubReleaseApiJson(payload, &release, &parseErr)) {
            m_release = release;
            const auto asset = m_release.assets.value(m_platformAssetKey);
            if (!asset.name.isEmpty() && asset.sha256.isEmpty() && !m_release.sha256SumsUrl.isEmpty()) {
                fetchSha256SumsForApiRelease(generation);
                return;
            }
            finalizeReleaseCheck(release);
            return;
        }
        m_lastCandidateError = parseErr;
    } else if (netErr != QNetworkReply::NoError) {
        m_lastCandidateError = updateNetworkErrorMessage(netErr);
    }

    tryNextApiCandidate(generation);
}

void UpdateService::fetchSha256SumsForApiRelease(int generation)
{
    const QString mirrorMode = m_setting ? m_setting->updateMirrorMode() : QStringLiteral("auto");
    const QString customMirror = m_setting ? m_setting->updateCustomMirror() : QString();
    m_candidates = UpdateLogic::buildCandidateUrls(
        m_release.sha256SumsUrl, mirrorMode, customMirror, m_preferredMirror);
    m_candidateIndex = 0;
    tryNextChecksumCandidate(generation);
}

void UpdateService::tryNextChecksumCandidate(int generation)
{
    if (generation != m_operationGeneration) {
        return;
    }
    if (m_candidateIndex >= m_candidates.size()) {
        finalizeReleaseCheck(m_release);
        return;
    }
    const UpdateLogic::MirrorCandidate candidate = m_candidates.at(m_candidateIndex++);
    QNetworkReply* reply = m_nam.get(makeUpdateRequest(candidate.url, kManifestTransferTimeoutMs));
    m_activeReply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, candidate, generation]() {
        if (generation != m_operationGeneration) {
            reply->deleteLater();
            return;
        }
        m_activeReply.clear();
        const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QNetworkReply::NetworkError netErr = reply->error();
        const QByteArray payload = reply->readAll();
        reply->deleteLater();

        if (netErr == QNetworkReply::NoError && statusCode >= 200 && statusCode < 300) {
            const QHash<QString, QString> sums = UpdateLogic::parseSha256Sums(payload);
            if (!sums.isEmpty()) {
                if (!candidate.prefix.isEmpty()) {
                    m_preferredMirror = candidate.prefix;
                }
                for (auto it = m_release.assets.begin(); it != m_release.assets.end(); ++it) {
                    const QString digest = sums.value(it.value().name);
                    if (!digest.isEmpty()) {
                        it.value().sha256 = digest;
                    }
                }
                finalizeReleaseCheck(m_release);
                return;
            }
        }
        tryNextChecksumCandidate(generation);
    });
}

void UpdateService::finalizeReleaseCheck(const UpdateLogic::UpdateRelease& release)
{
    m_release = release;
    m_selectedAsset = m_platformAssetKey.isEmpty()
        ? UpdateLogic::UpdateAsset{}
        : m_release.assets.value(m_platformAssetKey);

    const bool hasNewer = UpdateLogic::isNewerVersion(currentVersion(), m_release.version);
    const bool hasAssetForPlatform = !m_selectedAsset.url.isEmpty();

    m_updateAvailable = hasNewer && (hasAssetForPlatform || !m_release.releaseUrl.isEmpty());
    emit releaseInfoChanged();

    if (!m_updateAvailable) {
        setState(UpToDate);
        if (m_trayCheck) {
            emit trayCheckFinished(QStringLiteral("up-to-date"), currentVersion());
        }
        return;
    }

    setState(UpdateAvailable);
    if (m_trayCheck) {
        emit trayCheckFinished(QStringLiteral("update-available"), m_release.version);
        return;
    }
    const QString skipped = m_setting ? UpdateLogic::normalizeVersion(m_setting->skippedUpdateVersion()) : QString();
    if (m_silentCheck && skipped != m_release.version) {
        emit autoUpdatePromptRequested();
    }
}

void UpdateService::startUpdate()
{
    if (isDownloadingOrInstalling()) {
        return;
    }
    if (!m_updateAvailable || m_selectedAsset.url.isEmpty()) {
        setError(QStringLiteral("No downloadable update package is available for this platform"));
        setState(Error);
        return;
    }
    if (!m_canSelfUpdate && m_selectedAsset.kind != QLatin1String("exe")) {
        setError(QStringLiteral("TransAI cannot write to its installation folder. Download the update manually from the release page."));
        setState(Error);
        return;
    }

    clearActiveReply();
    ++m_operationGeneration;
    setError(QString());
    m_lastCandidateError.clear();
    m_downloadProgress = 0.0;
    m_downloadedBytes = 0;
    m_totalBytes = m_selectedAsset.size;
    m_downloadSpeedText.clear();
    emit progressChanged();

    const QString mirrorMode = m_setting ? m_setting->updateMirrorMode() : QStringLiteral("auto");
    const QString customMirror = m_setting ? m_setting->updateCustomMirror() : QString();
    m_candidates = UpdateLogic::buildCandidateUrls(
        m_selectedAsset.url, mirrorMode, customMirror, m_preferredMirror, m_release.extraMirrors);
    m_candidateIndex = 0;

    if (m_candidates.isEmpty()) {
        setError(QStringLiteral("No valid download mirror is available"));
        setState(Error);
        return;
    }

    setState(Downloading);
    tryNextDownloadCandidate();
}

void UpdateService::tryNextDownloadCandidate()
{
    const int gen = m_operationGeneration;
    if (m_candidateIndex >= m_candidates.size()) {
        if (!m_downloadPartPath.isEmpty()) {
            QFile::remove(m_downloadPartPath);
            m_downloadPartPath.clear();
        }
        setError(m_lastCandidateError.isEmpty()
                     ? QStringLiteral("Failed to download the update from all available mirrors")
                     : m_lastCandidateError);
        setState(Error);
        return;
    }

    const UpdateLogic::MirrorCandidate candidate = m_candidates.at(m_candidateIndex++);
    m_attemptError.clear();
    m_activeMirrorLabel = candidate.label;
    m_downloadProgress = 0.0;
    m_downloadedBytes = 0;
    m_totalBytes = m_selectedAsset.size;
    m_speedWindowBytes = 0;
    m_downloadSpeedText.clear();
    m_speedTimer.restart();
    emit progressChanged();

    // Place Linux AppImage downloads beside the target binary so final `mv` is
    // an atomic same-filesystem rename.
    QString targetDir = updateWorkDir();
    if (m_platformAssetKey == QLatin1String("linux-x64-appimage") && !m_installTarget.isEmpty()) {
        targetDir = QFileInfo(m_installTarget).absolutePath();
    }
    const QString baseName = m_selectedAsset.name.isEmpty()
        ? QStringLiteral("transai-update.pkg")
        : QFileInfo(m_selectedAsset.name).fileName();
    m_downloadPartPath = QDir(targetDir).filePath(QStringLiteral(".%1.part").arg(baseName));
    QFile::remove(m_downloadPartPath);

    m_downloadFile = std::make_unique<QFile>(m_downloadPartPath);
    if (!m_downloadFile->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        m_downloadFile.reset();
        setError(QStringLiteral("Could not create temporary download file"));
        setState(Error);
        return;
    }

    QNetworkReply* reply = m_nam.get(makeUpdateRequest(candidate.url, kDownloadTransferTimeoutMs));
    m_activeReply = reply;
    connect(reply, &QNetworkReply::readyRead, this, [this, reply, gen]() {
        handleDownloadReadyRead(reply, gen);
    });
    connect(reply, &QNetworkReply::downloadProgress, this, [this, gen](qint64 received, qint64 total) {
        handleDownloadProgress(received, total, gen);
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, candidate, gen]() {
        handleDownloadFinished(reply, candidate, gen);
    });
}

void UpdateService::handleDownloadReadyRead(QNetworkReply* reply, int generation)
{
    if (generation != m_operationGeneration || !m_downloadFile) {
        return;
    }
    const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if ((statusCode >= 400 && statusCode < 600) || isHtmlContentType(reply)) {
        m_attemptError = QStringLiteral("Mirror returned an unexpected error page");
        reply->abort();
        return;
    }
    const QByteArray chunk = reply->readAll();
    if (!chunk.isEmpty()) {
        if (m_downloadFile->write(chunk) != chunk.size()) {
            m_attemptError = QStringLiteral("Failed to write downloaded update to disk");
            reply->abort();
        }
    }
}

void UpdateService::handleDownloadProgress(qint64 received, qint64 total, int generation)
{
    if (generation != m_operationGeneration) {
        return;
    }
    m_downloadedBytes = received;
    if (total > 0) {
        m_totalBytes = total;
    }
    if (m_totalBytes > 0) {
        m_downloadProgress = qBound(0.0, static_cast<double>(m_downloadedBytes) / static_cast<double>(m_totalBytes), 1.0);
    }
    const qint64 elapsedMs = m_speedTimer.elapsed();
    if (elapsedMs >= kSpeedSampleWindowMs) {
        const qint64 deltaBytes = m_downloadedBytes - m_speedWindowBytes;
        const qint64 bytesPerSec = deltaBytes > 0 ? (deltaBytes * 1000 / elapsedMs) : 0;
        m_downloadSpeedText = UpdateLogic::formatSpeed(bytesPerSec);
        m_speedWindowBytes = m_downloadedBytes;
        m_speedTimer.restart();
    }
    emit progressChanged();
}

void UpdateService::handleDownloadFinished(QNetworkReply* reply,
                                           const UpdateLogic::MirrorCandidate& candidate,
                                           int generation)
{
    if (generation != m_operationGeneration) {
        reply->deleteLater();
        return;
    }
    m_activeReply.clear();

    if (m_downloadFile) {
        const QByteArray remaining = reply->readAll();
        if (!remaining.isEmpty()) {
            m_downloadFile->write(remaining);
        }
        m_downloadFile->flush();
        m_downloadFile->close();
        m_downloadFile.reset();
    }

    const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QNetworkReply::NetworkError netErr = reply->error();
    const bool htmlResp = isHtmlContentType(reply);
    reply->deleteLater();

    if (netErr != QNetworkReply::NoError || statusCode < 200 || statusCode >= 300 || htmlResp) {
        if (!m_attemptError.isEmpty()) {
            m_lastCandidateError = m_attemptError;
        } else if (htmlResp) {
            m_lastCandidateError = QStringLiteral("Mirror returned an invalid response");
        } else if (netErr != QNetworkReply::NoError) {
            m_lastCandidateError = updateNetworkErrorMessage(netErr);
        } else {
            m_lastCandidateError = QStringLiteral("Download failed with HTTP %1").arg(statusCode);
        }
        QFile::remove(m_downloadPartPath);
        tryNextDownloadCandidate();
        return;
    }

    if (!candidate.prefix.isEmpty()) {
        m_preferredMirror = candidate.prefix;
    }
    m_downloadProgress = 1.0;
    emit progressChanged();
    beginPackageVerification(m_downloadPartPath, generation);
}

void UpdateService::beginPackageVerification(const QString& filePath, int generation)
{
    setState(Verifying);
    const QString kind = m_selectedAsset.kind;
    const QString expectedSha = m_selectedAsset.sha256;
    const qint64 expectedSize = m_selectedAsset.size;

    (void)QtConcurrent::run([this, filePath, kind, expectedSha, expectedSize, generation]() {
        QString verifyErr;
        const bool ok = UpdateLogic::verifyDownloadedPackage(
            filePath, kind, expectedSha, expectedSize, &verifyErr);
        QMetaObject::invokeMethod(this, [this, ok, verifyErr, filePath, generation]() {
            if (generation != m_operationGeneration) {
                QFile::remove(filePath);
                return;
            }
            if (!ok) {
                m_lastCandidateError = verifyErr;
                QFile::remove(filePath);
                setState(Downloading);
                tryNextDownloadCandidate();
                return;
            }
            m_lastVerifiedPackagePath = filePath;
            emit packageVerified(filePath);
            if (m_skipRestartForTesting) {
                setState(Installing);
                return;
            }
            beginInstallAndRestart(filePath, generation);
        }, Qt::QueuedConnection);
    });
}

void UpdateService::beginInstallAndRestart(const QString& packagePath, int generation)
{
    setState(Installing);
    (void)QtConcurrent::run([this, packagePath, generation]() {
        QString installErr;
        const bool ok = launchPlatformUpdater(packagePath, &installErr);
        QMetaObject::invokeMethod(this, [this, ok, installErr, packagePath, generation]() {
            if (generation != m_operationGeneration) {
                return;
            }
            if (!ok) {
                QFile::remove(packagePath);
                setError(installErr.isEmpty()
                             ? QStringLiteral("Failed to install the downloaded update")
                             : installErr);
                setState(Error);
                return;
            }
            emit readyToRestartForUpdate();
        }, Qt::QueuedConnection);
    });
}

bool UpdateService::launchPlatformUpdater(const QString& packagePath, QString* error)
{
    const qint64 pid = QCoreApplication::applicationPid();
#ifdef Q_OS_WIN
    const QString workDir = updateWorkDir();
    const QString targetDir = m_installTarget;

    // Standard Windows installer (.exe built with Inno Setup): run unattended
    // silent upgrade into the current installation directory and relaunch.
    if (m_selectedAsset.kind == QLatin1String("exe")) {
        // Rename `.part` to a proper `.exe` filename before invoking it.
        const QString installerPath = QDir(workDir).filePath(
            QStringLiteral("TransAI-update-%1.exe").arg(pid));
        QFile::remove(installerPath);
        if (!QFile::rename(packagePath, installerPath)) {
            if (!QFile::copy(packagePath, installerPath)) {
                if (error) {
                    *error = QStringLiteral("Could not prepare Windows installer for execution");
                }
                return false;
            }
            QFile::remove(packagePath);
        }

        const QString scriptPath = QDir(workDir).filePath(
            QStringLiteral("apply-update-%1.cmd").arg(pid));
        const QString scriptContent = QStringLiteral(
            "@echo off\r\n"
            "chcp 65001 >nul\r\n"
            "setlocal\r\n"
            "set \"OLD_PID=%1\"\r\n"
            "set \"PKG=%2\"\r\n"
            "set \"DST=%3\"\r\n"
            "set /a TRIES=0\r\n"
            ":wait_loop\r\n"
            "tasklist /FI \"PID eq %OLD_PID%\" /FO CSV /NH 2>nul | find \"\"\"%OLD_PID%\"\"\" >nul\r\n"
            "if errorlevel 1 goto run_setup\r\n"
            "set /a TRIES+=1\r\n"
            "if %TRIES% GEQ 20 goto run_setup\r\n"
            "ping -n 2 127.0.0.1 >nul\r\n"
            "goto wait_loop\r\n"
            ":run_setup\r\n"
            "powershell.exe -NoProfile -NonInteractive -WindowStyle Hidden -Command \""
            "try { "
            "$p = Start-Process -FilePath $env:PKG -ArgumentList '/VERYSILENT','/SUPPRESSMSGBOXES','/NORESTART','/CLOSEAPPLICATIONS','/SP-',('/DIR=' + [char]34 + $env:DST + [char]34) -Verb RunAs -Wait -PassThru -ErrorAction Stop; "
            "if ($null -eq $p) { exit 1 }; "
            "exit $p.ExitCode "
            "} catch { exit 1 }\"\r\n"
            "set \"RC=%errorlevel%\"\r\n"
            "del /f /q \"%PKG%\" >nul 2>&1\r\n"
            "if \"%RC%\"==\"0\" start \"\" \"%DST%\\TransAI.exe\"\r\n"
            "del /f /q \"%~f0\" >nul 2>&1\r\n"
            "exit /b %RC%\r\n")
            .arg(QString::number(pid),
                 escapeCmdPath(installerPath),
                 escapeCmdPath(targetDir));

        QSaveFile scriptFile(scriptPath);
        if (!scriptFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            QFile::remove(installerPath);
            if (error) {
                *error = QStringLiteral("Could not create Windows updater script");
            }
            return false;
        }
        scriptFile.write(scriptContent.toUtf8());
        if (!scriptFile.commit()) {
            QFile::remove(installerPath);
            if (error) {
                *error = QStringLiteral("Could not save Windows updater script");
            }
            return false;
        }

        if (!spawnHiddenCmdScript(scriptPath, error)) {
            QFile::remove(scriptPath);
            QFile::remove(installerPath);
            return false;
        }
        return true;
    }

    // Portable ZIP archive fallback.
    const QString stagingDir = QDir(workDir).filePath(
        QStringLiteral("staging-%1").arg(QUuid::createUuid().toString(QUuid::Id128)));
    if (!extractZipWindows(packagePath, stagingDir, error)) {
        QDir(stagingDir).removeRecursively();
        return false;
    }
    const QString payloadRoot = UpdateLogic::locateExtractedPayloadRoot(stagingDir, QStringLiteral("TransAI.exe"));
    if (payloadRoot.isEmpty()) {
        QDir(stagingDir).removeRecursively();
        if (error) {
            *error = QStringLiteral("Update archive is missing TransAI.exe");
        }
        return false;
    }

    const QString scriptPath = QDir(workDir).filePath(
        QStringLiteral("apply-update-%1.cmd").arg(pid));
    // Note: QString::arg only substitutes %1..%5; single %VAR% stays literal
    // for cmd.exe environment expansion.
    const QString scriptContent = QStringLiteral(
        "@echo off\r\n"
        "chcp 65001 >nul\r\n"
        "setlocal\r\n"
        "set \"OLD_PID=%1\"\r\n"
        "set \"SRC=%2\"\r\n"
        "set \"DST=%3\"\r\n"
        "set \"STAGE=%4\"\r\n"
        "set \"PKG=%5\"\r\n"
        "set /a TRIES=0\r\n"
        ":wait_loop\r\n"
        "tasklist /FI \"PID eq %OLD_PID%\" /FO CSV /NH 2>nul | find \"\"\"%OLD_PID%\"\"\" >nul\r\n"
        "if errorlevel 1 goto copy_files\r\n"
        "set /a TRIES+=1\r\n"
        "if %TRIES% GEQ 20 goto copy_files\r\n"
        "ping -n 2 127.0.0.1 >nul\r\n"
        "goto wait_loop\r\n"
        ":copy_files\r\n"
        "robocopy \"%SRC%\" \"%DST%\" /E /NFL /NDL /NJH /NJS /NC /NS /NP /R:8 /W:1 >nul\r\n"
        "if errorlevel 8 exit /b 1\r\n"
        "start \"\" \"%DST%\\TransAI.exe\"\r\n"
        "del /f /q \"%PKG%\" >nul 2>&1\r\n"
        "rmdir /s /q \"%STAGE%\" >nul 2>&1\r\n"
        "del /f /q \"%~f0\" >nul 2>&1\r\n")
        .arg(QString::number(pid),
             escapeCmdPath(payloadRoot),
             escapeCmdPath(targetDir),
             escapeCmdPath(stagingDir),
             escapeCmdPath(packagePath));

    QSaveFile scriptFile(scriptPath);
    if (!scriptFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        QDir(stagingDir).removeRecursively();
        if (error) {
            *error = QStringLiteral("Could not create Windows updater script");
        }
        return false;
    }
    scriptFile.write(scriptContent.toUtf8());
    if (!scriptFile.commit()) {
        QDir(stagingDir).removeRecursively();
        if (error) {
            *error = QStringLiteral("Could not save Windows updater script");
        }
        return false;
    }

    if (!spawnHiddenCmdScript(scriptPath, error)) {
        QFile::remove(scriptPath);
        QDir(stagingDir).removeRecursively();
        return false;
    }
    return true;
#elif defined(Q_OS_LINUX)
    const QString workDir = updateWorkDir();
    if (m_platformAssetKey == QLatin1String("linux-x64-appimage")) {
        QFile::setPermissions(
            packagePath,
            QFile::permissions(packagePath)
                | QFileDevice::ExeOwner | QFileDevice::ExeGroup | QFileDevice::ExeOther);
        const QString scriptPath = QDir(workDir).filePath(
            QStringLiteral("apply-update-%1.sh").arg(pid));
        const QString scriptContent = QStringLiteral(
            "#!/bin/sh\n"
            "OLD_PID=\"$1\"\n"
            "SRC=\"$2\"\n"
            "DST=\"$3\"\n"
            "i=0\n"
            "while kill -0 \"$OLD_PID\" 2>/dev/null && [ \"$i\" -lt 150 ]; do\n"
            "  sleep 0.1\n"
            "  i=$((i + 1))\n"
            "done\n"
            "mv -f \"$SRC\" \"$DST\" || exit 1\n"
            "chmod +x \"$DST\"\n"
            "nohup \"$DST\" >/dev/null 2>&1 &\n"
            "rm -f \"$0\"\n");
        QSaveFile scriptFile(scriptPath);
        if (!scriptFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            if (error) *error = QStringLiteral("Could not create Linux updater script");
            return false;
        }
        scriptFile.write(scriptContent.toUtf8());
        if (!scriptFile.commit()) {
            if (error) *error = QStringLiteral("Could not save Linux updater script");
            return false;
        }
        QFile::setPermissions(scriptPath, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        if (!QProcess::startDetached(
                QStringLiteral("/bin/sh"),
                {scriptPath, QString::number(pid), packagePath, m_installTarget})) {
            QFile::remove(scriptPath);
            if (error) *error = QStringLiteral("Could not launch the updater helper process");
            return false;
        }
        return true;
    }

    // Extracted Linux tarball installation.
    const QString stagingDir = QDir(workDir).filePath(
        QStringLiteral("staging-%1").arg(QUuid::createUuid().toString(QUuid::Id128)));
    if (!extractTarGzLinux(packagePath, stagingDir, error)) {
        QDir(stagingDir).removeRecursively();
        return false;
    }
    const QString payloadRoot = UpdateLogic::locateExtractedPayloadRoot(stagingDir, QStringLiteral("bin/TransAI"));
    if (payloadRoot.isEmpty()) {
        QDir(stagingDir).removeRecursively();
        if (error) *error = QStringLiteral("Update archive is missing bin/TransAI");
        return false;
    }
    const QString scriptPath = QDir(workDir).filePath(
        QStringLiteral("apply-update-%1.sh").arg(pid));
    const QString scriptContent = QStringLiteral(
        "#!/bin/sh\n"
        "OLD_PID=\"$1\"\n"
        "SRC=\"$2\"\n"
        "DST=\"$3\"\n"
        "STAGE=\"$4\"\n"
        "PKG=\"$5\"\n"
        "i=0\n"
        "while kill -0 \"$OLD_PID\" 2>/dev/null && [ \"$i\" -lt 150 ]; do\n"
        "  sleep 0.1\n"
        "  i=$((i + 1))\n"
        "done\n"
        "cp -af \"$SRC\"/. \"$DST\"/ || exit 1\n"
        "chmod +x \"$DST/bin/TransAI\"\n"
        "nohup \"$DST/bin/TransAI\" >/dev/null 2>&1 &\n"
        "rm -rf \"$STAGE\" \"$PKG\" \"$0\"\n");
    QSaveFile scriptFile(scriptPath);
    if (!scriptFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        QDir(stagingDir).removeRecursively();
        if (error) *error = QStringLiteral("Could not create Linux updater script");
        return false;
    }
    scriptFile.write(scriptContent.toUtf8());
    if (!scriptFile.commit()) {
        QDir(stagingDir).removeRecursively();
        if (error) *error = QStringLiteral("Could not save Linux updater script");
        return false;
    }
    QFile::setPermissions(scriptPath, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    if (!QProcess::startDetached(
            QStringLiteral("/bin/sh"),
            {scriptPath, QString::number(pid), payloadRoot, m_installTarget, stagingDir, packagePath})) {
        QFile::remove(scriptPath);
        QDir(stagingDir).removeRecursively();
        if (error) *error = QStringLiteral("Could not launch the updater helper process");
        return false;
    }
    return true;
#else
    Q_UNUSED(pid);
    Q_UNUSED(packagePath);
    if (error) {
        *error = QStringLiteral("Self-update is not supported on this platform");
    }
    return false;
#endif
}

void UpdateService::cancelUpdate()
{
    ++m_operationGeneration;
    clearActiveReply();
    if (!m_downloadPartPath.isEmpty()) {
        QFile::remove(m_downloadPartPath);
        m_downloadPartPath.clear();
    }
    m_downloadProgress = 0.0;
    m_downloadedBytes = 0;
    m_downloadSpeedText.clear();
    emit progressChanged();
    if (m_updateAvailable) {
        setState(UpdateAvailable);
    } else if (m_state != Idle) {
        setState(Idle);
    }
}

void UpdateService::skipCurrentUpdate()
{
    if (!m_setting || m_release.version.isEmpty()) {
        return;
    }
    m_setting->skippedUpdateVersion(m_release.version);
    m_setting->updateConfig();
}

void UpdateService::openReleasePage() const
{
    QDesktopServices::openUrl(QUrl(releaseUrl()));
}
