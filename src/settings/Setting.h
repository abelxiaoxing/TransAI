#ifndef SETTING_H
#define SETTING_H

#include <QHash>
#include <QObject>
#include <QString>
#include <QStringList>

#include <memory>

#include "providers/ProviderDefaults.h"
#include "vision/VisionModelCapability.h"
#include "PropertyMacros.h"

class QJsonObject;
class SecretStore;

class Setting : public QObject
{
    Q_OBJECT
    // Missing keys use the default chord. An explicit empty string unbinds it.
    Q_PROPERTY_AUTO(QString, shortCut);
    Q_PROPERTY_AUTO(QString, screenshotShortCut);
    Q_PROPERTY_AUTO(QString, extractTextShortCut);
    // UI display language: "en" or "zh-CN" (already normalized; see
    // normalizedDisplayLanguage). QML's I18n singleton reads it and swaps
    // every bound string live, so no restart is needed after a change.
    Q_PROPERTY_AUTO(QString, displayLanguage);
    Q_PROPERTY(QString openaiApiServer READ openaiApiServer WRITE openaiApiServer NOTIFY openaiApiServerChanged)
    Q_PROPERTY(QString openaiApiKey READ openaiApiKey WRITE openaiApiKey NOTIFY openaiApiKeyChanged)
    Q_PROPERTY(bool acceptsApiKey READ acceptsApiKey NOTIFY openaiApiServerChanged)
    Q_PROPERTY(bool apiKeyReadFailed READ apiKeyReadFailed NOTIFY openaiApiKeyChanged)
    Q_PROPERTY_AUTO(QString, openaiModel);
    Q_PROPERTY_AUTO(QString, ollamaApiServer);
    Q_PROPERTY_AUTO(QString, ollamaModel);

    // Screenshot (multimodal) translation. screenshotTranslateMode is
    // "auto" | "vision" | "ocr" (routing is resolved by resolveScreenshotRoute()).
    // An empty screenshotVisionModel means "follow the current translation model".
    Q_PROPERTY_AUTO(QString, screenshotTranslateMode);
    Q_PROPERTY_AUTO(QString, screenshotVisionModel);
    Q_PROPERTY_AUTO(int, screenshotMaxImageWidth);
    Q_PROPERTY_AUTO(int, screenshotJpegQuality);
    Q_PROPERTY_AUTO(bool, ocrAutoCopy);

    // Main-view preference. Empty targetLanguage means "not set" (QML falls
    // back to the first entry of its language list).
    Q_PROPERTY_AUTO(QString, targetLanguage);
    // Reading font scale factor for the translation view (0.85..1.45, default 1.0).
    Q_PROPERTY_AUTO(double, fontScale);

    // Main-window geometry & position. 0 means "not set" for width/height;
    // hasWindowPosition gates windowX/windowY because (0, 0) is valid.
    // Restored on non-Wayland platforms when "Last position" is selected,
    // and always clamped to available screens via ensureWindowVisible().
    Q_PROPERTY_AUTO(int, windowWidth);
    Q_PROPERTY_AUTO(int, windowHeight);
    Q_PROPERTY_AUTO(bool, windowPinned);
    Q_PROPERTY_AUTO(bool, hasWindowPosition);
    Q_PROPERTY_AUTO(int, windowX);
    Q_PROPERTY_AUTO(int, windowY);
    Q_PROPERTY_AUTO(int, settingsWindowWidth);
    Q_PROPERTY_AUTO(int, settingsWindowHeight);

    // Launch at OS login (registered with --background).
    Q_PROPERTY_AUTO(bool, autoStart);
    // Position the main window near the cursor when triggered by a command
    // (non-Wayland platforms; disabled by default to preserve last position).
    Q_PROPERTY_AUTO(bool, followCursor);

    // Software auto-update preferences:
    //   autoCheckUpdates    — silent background check on startup (default true)
    //   updateMirrorMode    — "auto" (China mirrors + fallback) | "direct" | "custom"
    //   updateCustomMirror  — user-provided proxy prefix when mode is "custom"
    //   skippedUpdateVersion — version dismissed with "Skip this version"
    Q_PROPERTY_AUTO(bool, autoCheckUpdates);
    Q_PROPERTY_AUTO(QString, updateMirrorMode);
    Q_PROPERTY_AUTO(QString, updateCustomMirror);
    Q_PROPERTY_AUTO(QString, skippedUpdateVersion);

    // True when the API key currently lives in the OS keychain (and therefore
    // not in config.json). Read-only UI hint; updated by loadConfig() and
    // updateConfig().
    Q_PROPERTY(bool apiKeyStoredSecurely READ apiKeyStoredSecurely NOTIFY apiKeyStoredSecurelyChanged)

    // Incremented whenever a runtime vision-capability probe succeeds, fails
    // as unsupported, or is cleared; lets QML bindings refresh live.
    Q_PROPERTY(int visionCapabilitiesVersion READ visionCapabilitiesVersion NOTIFY visionCapabilitiesChanged)

    // Active-provider view, computed on demand from the per-provider values
    // above. No members and no NOTIFY signals: QML only reads these
    // imperatively (translate-request assembly, settings reload), so a cached
    // copy would be redundant state that could drift from the source values.
    Q_PROPERTY(QString apiServer READ apiServer)
    Q_PROPERTY(QString apiKey READ apiKey)
    Q_PROPERTY(QString model READ model)
    Q_PROPERTY(QString provider READ provider NOTIFY providerChanged)

    // Provider defaults exposed to QML (settings page) so the UI never
    // hardcodes URLs or model names in parallel with the C++ side.
    Q_PROPERTY(QString defaultOpenAiApiServer READ defaultOpenAiApiServer CONSTANT)
    Q_PROPERTY(QString defaultOllamaApiServer READ defaultOllamaApiServer CONSTANT)
    Q_PROPERTY(QString defaultOpenAiModel READ defaultOpenAiModel CONSTANT)
    Q_PROPERTY(QString defaultShortCut READ defaultShortCut CONSTANT)
    Q_PROPERTY(QString defaultScreenshotShortCut READ defaultScreenshotShortCut CONSTANT)
    Q_PROPERTY(QString defaultExtractTextShortCut READ defaultExtractTextShortCut CONSTANT)

    // Window geometry: single source of truth shared with main.qml (the window
    // sizes itself from these and loadConfig() clamps persisted values to the
    // same bounds).
    Q_PROPERTY(int defaultWindowWidth READ defaultWindowWidth CONSTANT)
    Q_PROPERTY(int defaultWindowHeight READ defaultWindowHeight CONSTANT)
    Q_PROPERTY(int minWindowWidth READ minWindowWidth CONSTANT)
    Q_PROPERTY(int minWindowHeight READ minWindowHeight CONSTANT)
    Q_PROPERTY(int maxWindowWidth READ maxWindowWidth CONSTANT)
    Q_PROPERTY(int maxWindowHeight READ maxWindowHeight CONSTANT)

public:
    static constexpr int kDefaultWindowWidth = 440;
    static constexpr int kDefaultWindowHeight = 192;
    static constexpr int kMinWindowWidth = 360;
    static constexpr int kMaxWindowWidth = 3840;
    static constexpr int kMinWindowHeight = 192;
    static constexpr int kMaxWindowHeight = 2160;

    explicit Setting(QObject* parent = nullptr);
    // Test seam: inject a fake SecretStore to exercise the keychain
    // read/migration/fallback logic deterministically.
    Setting(QObject* parent, std::unique_ptr<SecretStore> secretStore);
    // Out-of-line: unique_ptr<SecretStore> needs the complete type.
    ~Setting() override;

    // Maps any stored value onto the supported UI languages. "en" wins
    // verbatim; everything else — empty/unknown values included — resolves
    // zh* locales (stored or, when the value is empty, the system locale) to
    // "zh-CN" and all remaining locales to "en".
    static QString normalizedDisplayLanguage(const QString& language);

    // Empty stored values fall back to the provider defaults, mirroring the
    // request-time fallback in TranslationService/ModelDiscoveryService.
    QString apiServer() const
    {
        if (ProviderDefaults::isOllamaProvider(_provider)) {
            return _ollamaApiServer.trimmed().isEmpty() ? ProviderDefaults::ollamaApiServer() : _ollamaApiServer;
        }
        return _openaiApiServer.trimmed().isEmpty() ? ProviderDefaults::openAiApiServer() : _openaiApiServer;
    }
    QString openaiApiServer() const { return _openaiApiServer; }
    void openaiApiServer(const QString& server);
    QString openaiApiKey() const;
    void openaiApiKey(const QString& key);
    bool acceptsApiKey() const { return !m_serverOrigin.isEmpty(); }
    bool apiKeyReadFailed() const { return m_readFailed && m_serverOrigin == m_keyOrigin; }
    QString apiKey() const { return ProviderDefaults::isOllamaProvider(_provider) ? QString() : openaiApiKey(); }
    QString model() const
    {
        if (ProviderDefaults::isOllamaProvider(_provider)) {
            return _ollamaModel;
        }
        return _openaiModel.trimmed().isEmpty() ? ProviderDefaults::openAiDefaultModel() : _openaiModel;
    }
    QString provider() const { return _provider; }

    bool apiKeyStoredSecurely() const { return m_source == Source::Store && !openaiApiKey().isEmpty(); }
    int visionCapabilitiesVersion() const { return m_visionCapabilitiesVersion; }

    int defaultWindowWidth() const { return kDefaultWindowWidth; }
    int defaultWindowHeight() const { return kDefaultWindowHeight; }
    int minWindowWidth() const { return kMinWindowWidth; }
    int minWindowHeight() const { return kMinWindowHeight; }
    int maxWindowWidth() const { return kMaxWindowWidth; }
    int maxWindowHeight() const { return kMaxWindowHeight; }

    QString defaultOpenAiApiServer() const { return ProviderDefaults::openAiApiServer(); }
    QString defaultOllamaApiServer() const { return ProviderDefaults::ollamaApiServer(); }
    QString defaultOpenAiModel() const { return ProviderDefaults::openAiDefaultModel(); }
    QString defaultShortCut() const { return QStringLiteral("Alt+E"); }
    QString defaultScreenshotShortCut() const { return QStringLiteral("Alt+D"); }
    QString defaultExtractTextShortCut() const { return QStringLiteral("Alt+F"); }

    // Shared plausibility check for API keys (mirrors the server-side check
    // in TranslationService/ModelDiscoveryService, for use before calls).
    Q_INVOKABLE bool hasPlausibleApiKey(const QString& apiKey) const
    {
        return ProviderDefaults::isPlausibleApiKey(apiKey);
    }

    // Model actually used for screenshot translation: the explicit override
    // when set, otherwise the active provider's current model.
    Q_INVOKABLE QString effectiveScreenshotVisionModel() const
    {
        const QString overrideModel = _screenshotVisionModel.trimmed();
        return overrideModel.isEmpty() ? model() : overrideModel;
    }

    // Resolves the screenshot pipeline for the active provider/server/model:
    //   "vision"        — direct vision without fallback
    //   "vision-or-ocr" — try vision first; fall back to local OCR on rejection
    //   "ocr"           — direct local OCR -> text translation
    Q_INVOKABLE QString resolveScreenshotRoute(bool ocrAvailable) const;
    Q_INVOKABLE void recordVisionCapability(const QString& provider, const QString& apiServer,
                                            const QString& modelId, bool supported);
    Q_INVOKABLE void clearVisionCapabilities();
    Q_INVOKABLE void clearVisionCapabilitiesForActiveServer();
    // Runtime-verified status for UI hints:
    //   "confirmed-vision" | "confirmed-text-only" | "unknown".
    // Empty modelId defaults to effectiveScreenshotVisionModel().
    Q_INVOKABLE QString visionModelStatus(const QString& modelId = QString()) const;

    Q_INVOKABLE bool loadConfig();
    Q_INVOKABLE void updateConfig();
    Q_INVOKABLE void applyProviderConfig(QString provider);

signals:
    void providerChanged();
    void openaiApiServerChanged();
    void openaiApiKeyChanged();
    void apiKeyStoredSecurelyChanged();
    void visionCapabilitiesChanged();

private:
    QString _provider;
    void loadShortcuts(const QJsonObject& obj);
    QString m_configPath;
    std::unique_ptr<SecretStore> m_secretStore;
    // A missing marker in old configs allows a one-time legacy store lookup.
    // An explicit marker makes exactly one location authoritative, even if
    // the other contains a stale key after a failed rotation or removal.
    enum class Source { Legacy, Store, Config };
    Source m_source = Source::Config;
    QString _openaiApiServer;
    QString m_serverOrigin;
    QString m_keyOrigin;
    QString m_key;
    bool m_legacySlot = false;
    bool m_readFailed = false;
    QStringList m_retiredSlots;
    // Persisted runtime-learned vision support per (provider, server, model).
    QHash<QString, VisionModelCapability::LearnedSupport> m_visionCapabilities;
    int m_visionCapabilitiesVersion = 0;
    QString visionCapabilityKey(const QString& provider, const QString& apiServer, const QString& modelId) const;
    VisionModelCapability::LearnedSupport learnedVisionSupport(const QString& provider,
                                                               const QString& apiServer,
                                                               const QString& modelId) const;
    QString credentialSlot() const;
    void saveConfig(QJsonObject settings);
    bool writeConfigFile(QJsonObject& settings) const;
};

#endif // SETTING_H
