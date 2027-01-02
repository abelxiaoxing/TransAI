#include "settings/Setting.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QLocale>
#include <QSaveFile>
#include <QStandardPaths>
#include <QDebug>
#include <QUrl>

#include "providers/ProviderDefaults.h"
#include "settings/SecretStore.h"

namespace {
const char kOpenAIApiKeyInStoreKey[] = "openaiApiKeyInSecretStore";
const char kKeyOrigin[] = "openaiApiKeyOrigin";
const char kLegacySlot[] = "openaiApiKeyLegacySlot";
const char kRetiredSlots[] = "openaiApiKeyPendingRemovals";
const char kConfigFileName[] = "config.json";
// Pre-per-provider keys are read once and never written back.
const char kApiServerKey[] = "apiServer";
const char kApiKeyKey[] = "apiKey";
const char kModelKey[] = "model";
const char kOpenAIApiServerKey[] = "openaiApiServer";
const char kOpenAIModelKey[] = "openaiModel";
const char kOpenAIApiKeyKey[] = "openaiApiKey";
const char kOllamaApiServerKey[] = "ollamaApiServer";
const char kOllamaModelKey[] = "ollamaModel";
const char kShortCutKey[] = "shortCut";
const char kProviderKey[] = "provider";
const char kDisplayLanguageKey[] = "displayLanguage";
const char kScreenshotShortCutKey[] = "screenshotShortCut";
const char kExtractTextShortCutKey[] = "extractTextShortCut";
const char kScreenshotTranslateModeKey[] = "screenshotTranslateMode";
const char kScreenshotVisionModelKey[] = "screenshotVisionModel";
const char kScreenshotMaxImageWidthKey[] = "screenshotMaxImageWidth";
const char kScreenshotJpegQualityKey[] = "screenshotJpegQuality";
const char kOcrAutoCopyKey[] = "ocrAutoCopy";
const char kVisionModelCapabilitiesKey[] = "visionModelCapabilities";
const char kTargetLanguageKey[] = "targetLanguage";
const char kFontScaleKey[] = "fontScale";
const char kWindowWidthKey[] = "windowWidth";
const char kWindowHeightKey[] = "windowHeight";
const char kWindowPinnedKey[] = "windowPinned";
const char kWindowXKey[] = "windowX";
const char kWindowYKey[] = "windowY";
const char kSettingsWindowWidthKey[] = "settingsWindowWidth";
const char kSettingsWindowHeightKey[] = "settingsWindowHeight";
const char kAutoStartKey[] = "autoStart";
const char kFollowCursorKey[] = "followCursor";
const char kAutoCheckUpdatesKey[] = "autoCheckUpdates";
const char kUpdateMirrorModeKey[] = "updateMirrorMode";
const char kUpdateCustomMirrorKey[] = "updateCustomMirror";
const char kSkippedUpdateVersionKey[] = "skippedUpdateVersion";
const char kConfigVersionKey[] = "configVersion";
constexpr int kConfigVersion = 2;
constexpr int kDefaultMaxImageWidth = 1600;
constexpr int kDefaultJpegQuality = 85;

// Use the same QUrl parsing and trimming as ProviderEndpointBuilder. Empty
// input is deliberately *not* the default origin for credential purposes.
QString endpointOrigin(const QString& server)
{
    QUrl url(server.trimmed());
    if (!url.isValid() || url.host().isEmpty()
        || (url.scheme() != QLatin1String("https") && url.scheme() != QLatin1String("http"))) {
        return {};
    }
    url.setPort(url.port(url.scheme() == QLatin1String("https") ? 443 : 80));
    return url.toString(QUrl::RemoveUserInfo | QUrl::RemovePath | QUrl::RemoveQuery
                        | QUrl::RemoveFragment | QUrl::FullyEncoded);
}

QJsonObject migrateLegacyConfig(QJsonObject obj, int storedVersion)
{
    if (storedVersion >= kConfigVersion) {
        return obj;
    }
    const auto lift = [&obj](const char* legacyKey, const char* targetKey) {
        if (obj.contains(targetKey)) {
            return;
        }
        const QJsonValue legacy = obj.value(QLatin1String(legacyKey));
        if (legacy.isString()) {
            obj.insert(QLatin1String(targetKey), legacy);
        }
    };
    lift(kApiKeyKey, kOpenAIApiKeyKey);
    if (!ProviderDefaults::isOllamaProvider(obj.value(kProviderKey).toString())) {
        lift(kApiServerKey, kOpenAIApiServerKey);
        lift(kModelKey, kOpenAIModelKey);
    }
    return obj;
}

QStringList existingConfigCandidates()
{
    QStringList candidates;
    const QStringList appConfigDirs = QStandardPaths::standardLocations(QStandardPaths::AppConfigLocation);
    for (const QString& baseDir : appConfigDirs) {
        if (!baseDir.isEmpty()) {
            candidates << QDir(baseDir).filePath(kConfigFileName);
        }
    }
    return candidates;
}

QString resolveConfigPath()
{
    for (const QString& path : existingConfigCandidates()) {
        if (!path.isEmpty() && QFileInfo(path).exists() && QFileInfo(path).isFile()) {
            return path;
        }
    }

    const QString writableDir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    if (writableDir.isEmpty()) {
        return QString();
    }
    return QDir(writableDir).filePath(kConfigFileName);
}

void backupIfInvalidConfig(const QString& path)
{
    if (!QFileInfo(path).exists() || path.isEmpty()) {
        return;
    }
    const QString backupPath = path + ".invalid.bak";
    if (QFileInfo(backupPath).exists()) {
        return;
    }
    QFile::copy(path, backupPath);
}

bool ensureConfigDirExists(const QString& configPath)
{
    const QFileInfo info(configPath);
    return info.dir().exists() || info.dir().mkpath(".");
}
}

Setting::Setting(QObject* parent)
    : Setting(parent, createPlatformSecretStore())
{
}

Setting::~Setting() = default;

Setting::Setting(QObject* parent, std::unique_ptr<SecretStore> secretStore)
    : QObject(parent)
    , m_secretStore(std::move(secretStore))
{
    // QString members default to empty; only the non-empty defaults need to
    // be spelled out here.
    _openaiApiServer = ProviderDefaults::openAiApiServer();
    m_serverOrigin = endpointOrigin(_openaiApiServer);
    _openaiModel = ProviderDefaults::openAiDefaultModel();
    _ollamaApiServer = ProviderDefaults::ollamaApiServer();
    _provider = ProviderDefaults::ProviderIds::openAi();
    // Screenshot-translation defaults: vision-first, follow current model.
    _screenshotTranslateMode = "auto";
    _screenshotMaxImageWidth = kDefaultMaxImageWidth;
    _screenshotJpegQuality = kDefaultJpegQuality;
    _ocrAutoCopy = true;
    // Main-view preference: empty targetLanguage = "not set" (QML falls back
    // to the first entry of its language list).
    // Window geometry: 0 = not set (QML falls back to its default geometry).
    _fontScale = 1.0;
    _windowWidth = 0;
    _windowHeight = 0;
    _windowPinned = false;
    _hasWindowPosition = false;
    _windowX = 0;
    _windowY = 0;
    _settingsWindowWidth = 0;
    _settingsWindowHeight = 0;
    loadShortcuts({});
    // System & update defaults.
    _autoStart = false;
    _followCursor = false;
    _autoCheckUpdates = true;
    _updateMirrorMode = QStringLiteral("auto");
    // First launch (config without a displayLanguage key) follows the system
    // UI language; normalizedDisplayLanguage handles that fallback.
    _displayLanguage = normalizedDisplayLanguage(QString());

    m_configPath = resolveConfigPath();
    if (m_configPath.isEmpty()) {
        qWarning() << "No writable config location found";
        return;
    }

    if (!ensureConfigDirExists(m_configPath)) {
        qWarning() << "Failed to create config directory:" << m_configPath;
        return;
    }

    QFile configFile(m_configPath);
    if (configFile.exists()) {
        if (!loadConfig()) {
            backupIfInvalidConfig(m_configPath);
            qWarning() << "Invalid config file is kept and backed up to .invalid.bak:" << m_configPath;
        }
    } else {
        updateConfig();
    }
}

QString Setting::normalizedDisplayLanguage(const QString& language)
{
    if (language.compare(QLatin1String("en"), Qt::CaseInsensitive) == 0) {
        return QStringLiteral("en");
    }
    // Anything else — including empty or unknown values — resolves zh* locales
    // to the single supported Chinese variant and every other locale to
    // English. An empty value probes the system locale, so a first launch
    // without the key follows the system UI language.
    const QString probe = language.trimmed().isEmpty() ? QLocale::system().name() : language;
    if (QLocale(probe).language() == QLocale::Chinese) {
        return QStringLiteral("zh-CN");
    }
    return QStringLiteral("en");
}

void Setting::loadShortcuts(const QJsonObject& obj)
{
    // A new default must never take a chord from an existing custom binding.
    const auto shortcut = [&obj](const char* key, const QString& fallback) {
        if (obj.contains(key)) return obj.value(key).toString();
        for (const char* other : {kShortCutKey, kScreenshotShortCutKey, kExtractTextShortCutKey}) {
            if (obj.value(other).toString().trimmed().compare(fallback, Qt::CaseInsensitive) == 0)
                return QString();
        }
        return fallback;
    };
    _shortCut = shortcut(kShortCutKey, defaultShortCut());
    _screenshotShortCut = shortcut(kScreenshotShortCutKey, defaultScreenshotShortCut());
    _extractTextShortCut = shortcut(kExtractTextShortCutKey, defaultExtractTextShortCut());
}

bool Setting::loadConfig()
{
    QFile file(m_configPath);
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning() << "Failed to open config file for read:" << m_configPath;
        return false;
    }

    QJsonParseError parseError{};
    QByteArray rawData = file.readAll();
    file.close();
    if (rawData.startsWith("\xEF\xBB\xBF")) {
        rawData.remove(0, 3);
    }

    const QJsonDocument doc = QJsonDocument::fromJson(rawData.trimmed(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        qWarning() << "Invalid config JSON:" << parseError.errorString() << m_configPath;
        return false;
    }

    const QJsonObject rawObject = doc.object();
    const int storedVersion = rawObject.value(kConfigVersionKey).toInt(0);
    if (storedVersion > kConfigVersion) {
        qWarning() << "config.json was written by a newer TransAI (configVersion" << storedVersion
                   << "> " << kConfigVersion << "); unknown keys are ignored";
    }
    QJsonObject obj = migrateLegacyConfig(rawObject, storedVersion);

    _provider = ProviderDefaults::normalizedProviderName(obj.value(kProviderKey).toString(ProviderDefaults::ProviderIds::openAi()));

    // "Key present but empty" is preserved as empty (the derived active view
    // falls back to the default); "key absent" falls back to the default.
    // Legacy top-level keys were already lifted into these per-provider keys
    // by migrateLegacyConfig().
    const QString storedOpenAiServer = obj.value(kOpenAIApiServerKey).toString();
    _openaiApiServer = (storedOpenAiServer.trimmed().isEmpty() && !obj.contains(kOpenAIApiServerKey))
        ? ProviderDefaults::openAiApiServer()
        : storedOpenAiServer;

    m_serverOrigin = endpointOrigin(_openaiApiServer);
    const bool hasOrigin = obj.contains(kKeyOrigin);
    // Record the original endpoint even when its store cannot be opened.
    // Later address edits must not get a second chance to infer a binding.
    m_keyOrigin = hasOrigin ? endpointOrigin(obj.value(kKeyOrigin).toString()) : m_serverOrigin;
    if (!hasOrigin && storedVersion < 2) {
        // A partly migrated file can have two different servers. Only pair
        // fields from the same layout. Keep an ambiguous key unbound rather
        // than giving it to a default or to the active Ollama endpoint.
        if (!rawObject.contains(kOpenAIApiKeyKey) && (rawObject.contains(kApiKeyKey)
            || rawObject.contains(kApiServerKey) || !rawObject.contains(kOpenAIApiServerKey))) {
            m_keyOrigin = ProviderDefaults::isOllamaProvider(_provider) ? QString()
                : endpointOrigin(rawObject.value(kApiServerKey).toString(ProviderDefaults::openAiApiServer()));
        } else if (rawObject.contains(kOpenAIApiKeyKey) && !rawObject.contains(kOpenAIApiServerKey)
                   && rawObject.contains(kApiServerKey)) {
            m_keyOrigin.clear();
        }
    }
    m_legacySlot = obj.value(kLegacySlot).toBool(!hasOrigin);
    m_retiredSlots.clear();
    for (const auto& slot : obj.value(kRetiredSlots).toArray()) {
        m_retiredSlots.append(slot.toString());
    }
    const QJsonValue marker = obj.value(kOpenAIApiKeyInStoreKey);
    m_source = !marker.isBool() ? Source::Legacy : marker.toBool() ? Source::Store : Source::Config;
    const QString plaintext = obj.value(kOpenAIApiKeyKey).toString().trimmed();
    m_key = m_source == Source::Store ? QString() : plaintext;
    m_readFailed = false;
    if (m_source != Source::Config) {
        const auto result = m_secretStore
            ? m_secretStore->read(credentialSlot()) : SecretStore::ReadResult{SecretStore::Status::Error};
        switch (result.status) {
        case SecretStore::Status::Error:
            m_readFailed = true;
            m_key = plaintext; // Preserve even a redundant copy until a successful read.
            break; // Keep the source and binding; no write or delete on save.
        case SecretStore::Status::Present:
            m_key = result.value.trimmed();
            m_source = Source::Store;
            break;
        case SecretStore::Status::Absent:
            m_source = Source::Config;
            m_legacySlot = false;
            break;
        }
    }

    _openaiModel = obj.value(kOpenAIModelKey).toString();
    if (_openaiModel.trimmed().isEmpty() && !obj.contains(kOpenAIModelKey)) {
        _openaiModel = ProviderDefaults::openAiDefaultModel();
    }

    _ollamaApiServer = obj.value(kOllamaApiServerKey).toString();
    if (!obj.contains(kOllamaApiServerKey)) {
        _ollamaApiServer = ProviderDefaults::ollamaApiServer();
    }
    _ollamaModel = obj.value(kOllamaModelKey).toString();
    loadShortcuts(obj);

    const QString mode = obj.value(kScreenshotTranslateModeKey).toString().trimmed().toLower();
    _screenshotTranslateMode = (mode == QLatin1String("vision") || mode == QLatin1String("ocr"))
        ? mode
        : QStringLiteral("auto");
    _screenshotVisionModel = obj.value(kScreenshotVisionModelKey).toString();
    _screenshotMaxImageWidth = obj.value(kScreenshotMaxImageWidthKey).toInt(kDefaultMaxImageWidth);
    if (_screenshotMaxImageWidth <= 0) {
        _screenshotMaxImageWidth = kDefaultMaxImageWidth;
    }
    _screenshotJpegQuality = obj.value(kScreenshotJpegQualityKey).toInt(kDefaultJpegQuality);
    if (_screenshotJpegQuality <= 0 || _screenshotJpegQuality > 100) {
        _screenshotJpegQuality = kDefaultJpegQuality;
    }
    const bool parsedOcrAutoCopy = obj.value(kOcrAutoCopyKey).toBool(true);
    if (_ocrAutoCopy != parsedOcrAutoCopy) {
        _ocrAutoCopy = parsedOcrAutoCopy;
        emit ocrAutoCopyChanged();
    }

    // Runtime-learned vision capability map per (provider, server, model).
    m_visionCapabilities.clear();
    const QJsonObject capabilitiesObj = obj.value(kVisionModelCapabilitiesKey).toObject();
    for (auto it = capabilitiesObj.constBegin(); it != capabilitiesObj.constEnd(); ++it) {
        if (!it.key().isEmpty() && it.value().isBool()) {
            const QStringList parts = it.key().split(QLatin1Char('\n'));
            const QString key = parts.size() == 3
                ? visionCapabilityKey(parts[0], parts[1], parts[2])
                : it.key();
            if (!key.isEmpty()) {
                m_visionCapabilities.insert(
                    key,
                    it.value().toBool()
                        ? VisionModelCapability::LearnedSupport::Supported
                        : VisionModelCapability::LearnedSupport::Unsupported);
            }
        }
    }
    ++m_visionCapabilitiesVersion;
    emit visionCapabilitiesChanged();

    // Main-view preference (absent = not set).
    _targetLanguage = obj.value(kTargetLanguageKey).toString();
    const double rawFontScale = obj.value(kFontScaleKey).toDouble(1.0);
    const double clampedFontScale = (rawFontScale >= 0.85 && rawFontScale <= 1.45) ? rawFontScale : 1.0;
    if (!qFuzzyCompare(_fontScale, clampedFontScale)) {
        _fontScale = clampedFontScale;
        emit fontScaleChanged();
    }

    // Window geometry (absent/invalid = 0, QML falls back to its defaults).
    const auto dimension = [&obj](const char* key, int minimum, int maximum) {
        const int value = obj.value(key).toInt();
        return value >= minimum && value <= maximum ? value : 0;
    };
    _windowWidth = dimension(kWindowWidthKey, kMinWindowWidth, kMaxWindowWidth);
    _windowHeight = dimension(kWindowHeightKey, kMinWindowHeight, kMaxWindowHeight);
    const bool parsedWindowPinned = obj.value(kWindowPinnedKey).toBool(false);
    if (_windowPinned != parsedWindowPinned) {
        _windowPinned = parsedWindowPinned;
        emit windowPinnedChanged();
    }
    const bool hasPos = obj.value(kWindowXKey).isDouble() && obj.value(kWindowYKey).isDouble();
    _hasWindowPosition = hasPos;
    _windowX = hasPos ? obj.value(kWindowXKey).toInt() : 0;
    _windowY = hasPos ? obj.value(kWindowYKey).toInt() : 0;
    _settingsWindowWidth = dimension(kSettingsWindowWidthKey, kMinWindowWidth, kMaxWindowWidth);
    _settingsWindowHeight = dimension(kSettingsWindowHeightKey, kMinWindowHeight, kMaxWindowHeight);

    // Launch-at-login & auto-update settings (absent = defaults).
    const bool parsedAutoStart = obj.value(kAutoStartKey).toBool(false);
    if (_autoStart != parsedAutoStart) {
        _autoStart = parsedAutoStart;
        emit autoStartChanged();
    }
    const bool parsedFollowCursor = obj.value(kFollowCursorKey).toBool(false);
    if (_followCursor != parsedFollowCursor) {
        _followCursor = parsedFollowCursor;
        emit followCursorChanged();
    }
    const bool parsedAutoCheck = obj.value(kAutoCheckUpdatesKey).toBool(true);
    if (_autoCheckUpdates != parsedAutoCheck) {
        _autoCheckUpdates = parsedAutoCheck;
        emit autoCheckUpdatesChanged();
    }
    const QString rawMirrorMode = obj.value(kUpdateMirrorModeKey).toString().trimmed().toLower();
    const QString parsedMirrorMode = (rawMirrorMode == QLatin1String("direct") || rawMirrorMode == QLatin1String("custom"))
        ? rawMirrorMode
        : QStringLiteral("auto");
    if (_updateMirrorMode != parsedMirrorMode) {
        _updateMirrorMode = parsedMirrorMode;
        emit updateMirrorModeChanged();
    }
    const QString parsedCustomMirror = obj.value(kUpdateCustomMirrorKey).toString().trimmed();
    if (_updateCustomMirror != parsedCustomMirror) {
        _updateCustomMirror = parsedCustomMirror;
        emit updateCustomMirrorChanged();
    }
    const QString parsedSkippedVersion = obj.value(kSkippedUpdateVersionKey).toString().trimmed();
    if (_skippedUpdateVersion != parsedSkippedVersion) {
        _skippedUpdateVersion = parsedSkippedVersion;
        emit skippedUpdateVersionChanged();
    }

    const QString parsedDisplayLanguage = normalizedDisplayLanguage(obj.value(kDisplayLanguageKey).toString());
    if (_displayLanguage != parsedDisplayLanguage) {
        _displayLanguage = parsedDisplayLanguage;
        emit displayLanguageChanged();
    }

    emit openaiApiServerChanged();
    emit openaiApiKeyChanged();
    emit apiKeyStoredSecurelyChanged();
    const bool resolvedLegacy = m_source != Source::Legacy && !marker.isBool();
    const bool plaintextNeedsSync = m_source == Source::Config && (!m_key.isEmpty() || marker.toBool());
    const bool storeNeedsMigration = m_source == Source::Store && !m_readFailed && (m_legacySlot || !plaintext.isEmpty());
    if (!hasOrigin || resolvedLegacy || plaintextNeedsSync || storeNeedsMigration || !m_retiredSlots.isEmpty()) {
        // Migration is not a user save: preserve unrelated settings and
        // future versions while removing the old top-level plaintext.
        obj.insert(kConfigVersionKey, qMax(storedVersion, kConfigVersion));
        obj.remove(kApiServerKey);
        obj.remove(kApiKeyKey);
        obj.remove(kModelKey);
        saveConfig(obj);
    }
    return true;
}

QString Setting::credentialSlot() const
{
    return m_legacySlot ? QString::fromLatin1(kOpenAIApiKeyKey)
                        : QStringLiteral("openaiApiKey:") + m_keyOrigin;
}

void Setting::openaiApiServer(const QString& server)
{
    if (_openaiApiServer == server) {
        return;
    }
    _openaiApiServer = server;
    const QString origin = endpointOrigin(server);
    const bool changedOrigin = m_serverOrigin != origin;
    m_serverOrigin = origin;
    emit openaiApiServerChanged();
    if (changedOrigin) {
        emit openaiApiKeyChanged();
        emit apiKeyStoredSecurelyChanged();
    }
}

QString Setting::openaiApiKey() const
{
    return acceptsApiKey() && m_keyOrigin == m_serverOrigin && !(m_readFailed && m_source == Source::Store)
        ? m_key : QString();
}

void Setting::openaiApiKey(const QString& key)
{
    const QString trimmed = key.trimmed();
    if (!trimmed.isEmpty() && !acceptsApiKey()) {
        return;
    }
    if (!m_readFailed && m_keyOrigin == m_serverOrigin && trimmed == m_key) {
        return;
    }
    if (m_source != Source::Config || !m_key.isEmpty() || m_legacySlot) {
        const QString previousSlot = credentialSlot();
        if (!m_retiredSlots.contains(previousSlot)) {
            m_retiredSlots.append(previousSlot);
        }
    }
    m_legacySlot = false;
    m_source = Source::Config;
    m_readFailed = false;
    m_key = trimmed;
    m_keyOrigin = m_serverOrigin;
    if (!trimmed.isEmpty()) {
        m_retiredSlots.removeAll(credentialSlot()); // Rotating in the same slot.
    }
    emit openaiApiKeyChanged();
    emit apiKeyStoredSecurelyChanged();
}

void Setting::applyProviderConfig(QString provider)
{
    const QString normalized = ProviderDefaults::normalizedProviderName(provider);
    if (_provider == normalized) {
        return;
    }
    _provider = normalized;
    emit providerChanged();
}

void Setting::updateConfig()
{
    QJsonObject settings{
        {kConfigVersionKey, kConfigVersion},
        {kShortCutKey, _shortCut},
        {kProviderKey, _provider},
        {kDisplayLanguageKey, _displayLanguage},
        {kOpenAIApiServerKey, _openaiApiServer},
        {kOpenAIModelKey, _openaiModel},
        {kOllamaApiServerKey, _ollamaApiServer},
        {kOllamaModelKey, _ollamaModel},
        {kScreenshotShortCutKey, _screenshotShortCut},
        {kExtractTextShortCutKey, _extractTextShortCut},
        {kScreenshotTranslateModeKey, _screenshotTranslateMode},
        {kScreenshotVisionModelKey, _screenshotVisionModel},
        {kScreenshotMaxImageWidthKey, _screenshotMaxImageWidth},
        {kScreenshotJpegQualityKey, _screenshotJpegQuality},
        {kOcrAutoCopyKey, _ocrAutoCopy},
        {kTargetLanguageKey, _targetLanguage},
        {kFontScaleKey, qBound(0.85, _fontScale, 1.45)},
        {kWindowWidthKey, _windowWidth},
        {kWindowHeightKey, _windowHeight},
        {kWindowPinnedKey, _windowPinned},
        {kSettingsWindowWidthKey, _settingsWindowWidth},
        {kSettingsWindowHeightKey, _settingsWindowHeight},
        {kAutoStartKey, _autoStart},
        {kFollowCursorKey, _followCursor},
        {kAutoCheckUpdatesKey, _autoCheckUpdates},
        {kUpdateMirrorModeKey, _updateMirrorMode},
        {kUpdateCustomMirrorKey, _updateCustomMirror},
        {kSkippedUpdateVersionKey, _skippedUpdateVersion},
    };
    if (_hasWindowPosition) {
        settings.insert(kWindowXKey, _windowX);
        settings.insert(kWindowYKey, _windowY);
    }
    if (!m_visionCapabilities.isEmpty()) {
        QJsonObject capabilitiesObj;
        for (auto it = m_visionCapabilities.constBegin(); it != m_visionCapabilities.constEnd(); ++it) {
            if (it.value() == VisionModelCapability::LearnedSupport::Supported) {
                capabilitiesObj.insert(it.key(), true);
            } else if (it.value() == VisionModelCapability::LearnedSupport::Unsupported) {
                capabilitiesObj.insert(it.key(), false);
            }
        }
        if (!capabilitiesObj.isEmpty()) {
            settings.insert(kVisionModelCapabilitiesKey, capabilitiesObj);
        }
    }
    saveConfig(settings);
}

void Setting::saveConfig(QJsonObject settings)
{
    if (m_configPath.isEmpty()) {
        return;
    }

    // A securely stored legacy value stays authoritative if copying it to
    // the scoped slot fails. Never downgrade it to the plaintext fallback.
    const bool sync = m_source == Source::Config || (m_source == Source::Store && m_legacySlot && !m_readFailed);
    if (sync && !m_key.isEmpty() && !m_keyOrigin.isEmpty() && m_secretStore) {
        const QString slot = QStringLiteral("openaiApiKey:") + m_keyOrigin;
        if (m_secretStore->write(slot, m_key)) {
            const auto result = m_secretStore->read(slot);
            if (result.status == SecretStore::Status::Present && result.value == m_key) {
                if (m_legacySlot) {
                    m_retiredSlots.append(credentialSlot());
                    m_retiredSlots.removeAll(slot);
                    m_legacySlot = false;
                }
                m_source = Source::Store;
                emit apiKeyStoredSecurelyChanged();
            } else if (m_legacySlot && !m_retiredSlots.contains(slot)) {
                // A write may have succeeded despite a failed verification.
                // The original slot remains authoritative; retire the copy.
                m_retiredSlots.append(slot);
            }
        }
    }
    if (!writeConfigFile(settings) || m_retiredSlots.isEmpty() || !m_secretStore) {
        return;
    }
    // Commit the replacement/clear before discarding any previous secret.
    // The tombstone survives an unavailable backend or a process restart.
    const auto removed = m_retiredSlots.removeIf([this](const QString& slot) {
        return m_secretStore->remove(slot);
    });
    if (removed) {
        writeConfigFile(settings);
    }
}

bool Setting::writeConfigFile(QJsonObject& obj) const
{
    obj.insert(kOpenAIApiKeyKey, m_source == Source::Store && !m_readFailed ? QString() : m_key);
    obj.insert(kKeyOrigin, m_keyOrigin);
    obj.insert(kLegacySlot, m_legacySlot);
    if (m_source != Source::Legacy) {
        obj.insert(kOpenAIApiKeyInStoreKey, m_source == Source::Store);
    }
    if (!m_retiredSlots.isEmpty()) {
        obj.insert(kRetiredSlots, QJsonArray::fromStringList(m_retiredSlots));
    } else {
        obj.remove(kRetiredSlots);
    }

    QSaveFile file(m_configPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
        qWarning() << "Failed to open config file for write:" << m_configPath;
        return false;
    }
    file.write(QJsonDocument(obj).toJson(QJsonDocument::Compact));
    if (!file.commit()) {
        qWarning() << "Failed to commit config file:" << file.errorString();
        return false;
    }
#ifdef Q_OS_UNIX
    // The config contains the API key in plain text; keep it private.
    QFile::setPermissions(m_configPath, QFile::ReadOwner | QFile::WriteOwner);
#endif
    return true;
}

QString Setting::visionCapabilityKey(const QString& provider, const QString& apiServer, const QString& modelId) const
{
    const QString normProvider = ProviderDefaults::normalizedProviderName(provider);
    const QString effectiveServer = apiServer.trimmed().isEmpty()
        ? ProviderDefaults::defaultApiServerForProvider(normProvider)
        : apiServer;
    return VisionModelCapability::cacheKey(normProvider, effectiveServer, modelId);
}

VisionModelCapability::LearnedSupport Setting::learnedVisionSupport(const QString& provider,
                                                                    const QString& apiServer,
                                                                    const QString& modelId) const
{
    const QString key = visionCapabilityKey(provider, apiServer, modelId);
    if (key.isEmpty()) {
        return VisionModelCapability::LearnedSupport::Unknown;
    }
    return m_visionCapabilities.value(key, VisionModelCapability::LearnedSupport::Unknown);
}

QString Setting::resolveScreenshotRoute(bool ocrAvailable) const
{
    const QString modelId = effectiveScreenshotVisionModel();
    const auto learned = learnedVisionSupport(_provider, apiServer(), modelId);
    switch (VisionModelCapability::decideScreenshotRoute(_screenshotTranslateMode, learned, ocrAvailable)) {
    case VisionModelCapability::ScreenshotRoute::VisionOnly:
        return QStringLiteral("vision");
    case VisionModelCapability::ScreenshotRoute::VisionWithOcrFallback:
        return QStringLiteral("vision-or-ocr");
    case VisionModelCapability::ScreenshotRoute::OcrOnly:
        return QStringLiteral("ocr");
    }
    return QStringLiteral("vision");
}

void Setting::recordVisionCapability(const QString& provider, const QString& apiServer,
                                     const QString& modelId, bool supported)
{
    const QString key = visionCapabilityKey(provider, apiServer, modelId);
    if (key.isEmpty()) {
        return;
    }
    const auto next = supported
        ? VisionModelCapability::LearnedSupport::Supported
        : VisionModelCapability::LearnedSupport::Unsupported;
    if (m_visionCapabilities.value(key, VisionModelCapability::LearnedSupport::Unknown) == next) {
        return;
    }
    m_visionCapabilities.insert(key, next);
    ++m_visionCapabilitiesVersion;
    emit visionCapabilitiesChanged();
    updateConfig();
}

void Setting::clearVisionCapabilities()
{
    if (m_visionCapabilities.isEmpty()) {
        return;
    }
    m_visionCapabilities.clear();
    ++m_visionCapabilitiesVersion;
    emit visionCapabilitiesChanged();
    updateConfig();
}

void Setting::clearVisionCapabilitiesForActiveServer()
{
    if (m_visionCapabilities.isEmpty()) {
        return;
    }
    const QString normProvider = ProviderDefaults::normalizedProviderName(_provider);
    const QString server = apiServer();
    const QString effectiveServer = server.trimmed().isEmpty()
        ? ProviderDefaults::defaultApiServerForProvider(normProvider)
        : server;
    const QString prefix = VisionModelCapability::serverKeyPrefix(normProvider, effectiveServer);
    bool removed = false;
    for (auto it = m_visionCapabilities.begin(); it != m_visionCapabilities.end(); ) {
        if (it.key().startsWith(prefix)) {
            it = m_visionCapabilities.erase(it);
            removed = true;
        } else {
            ++it;
        }
    }
    if (!removed) {
        return;
    }
    ++m_visionCapabilitiesVersion;
    emit visionCapabilitiesChanged();
    updateConfig();
}

QString Setting::visionModelStatus(const QString& modelId) const
{
    const QString effective = modelId.trimmed().isEmpty() ? effectiveScreenshotVisionModel() : modelId.trimmed();
    if (effective.isEmpty()) {
        return QStringLiteral("unknown");
    }
    const auto learned = learnedVisionSupport(_provider, apiServer(), effective);
    if (learned == VisionModelCapability::LearnedSupport::Supported) {
        return QStringLiteral("confirmed-vision");
    }
    if (learned == VisionModelCapability::LearnedSupport::Unsupported) {
        return QStringLiteral("confirmed-text-only");
    }
    return QStringLiteral("unknown");
}
