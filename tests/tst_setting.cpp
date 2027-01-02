#include <QtTest>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>

#include "settings/Setting.h"
#include "settings/SecretStore.h"

namespace {
// In-memory SecretStore for deterministic keychain-integration tests.
class FakeSecretStore : public SecretStore
{
public:
    bool available = true;
    bool failRead = false;
    bool failWrite = false;
    bool discardWrite = false;
    bool failRemove = false;
    QHash<QString, QString> values;
    // Counts how often the keychain is touched: saveConfig() runs on every
    // settings edit, so unchanged keys must not round-trip to the backend.
    int writeCount = 0;
    int readCount = 0;
    int removeCount = 0;

    ReadResult read(const QString& key) override
    {
        ++readCount;
        if (!available || failRead) {
            return {Status::Error};
        }
        const auto it = values.constFind(key);
        return it == values.cend() ? ReadResult{Status::Absent} : ReadResult{Status::Present, it.value()};
    }
    bool write(const QString& key, const QString& value) override
    {
        ++writeCount;
        if (!available || failWrite) {
            return false;
        }
        if (!discardWrite) {
            values.insert(key, value);
        }
        return true;
    }
    bool remove(const QString& key) override
    {
        ++removeCount;
        if (!available || failRemove) {
            return false;
        }
        values.remove(key);
        return true;
    }
};
} // namespace

// Round-trip tests for the Setting persistence layer. QStandardPaths test
// mode redirects AppConfigLocation to an isolated per-test-binary directory,
// so the real user config is never touched.
class TestSetting : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();

    void defaultsForFreshConfig();
    void shortcutsAndSettingsSizeRoundTrip();
    void targetLanguageRoundTrip();
    void unknownLanguageNameIsPreserved();
    void secretStoreWinsOverConfigPlaintext();
    void plaintextKeyMigratedAndCleared();
    void saveWritesStoreAndDropsPlaintext();
    void unavailableStoreKeepsPlaintext();
    void emptyKeyRemovesFromStore();
    void unchangedKeySkipsKeychainWrite();
    void failedKeychainWriteIsRetriedOnNextSave();
    void legacyTopLevelKeysAreMigrated();
    void readFailurePreservesStoredKey();
    void unreadableLegacyKeyPreservesBinding();
    void failedRotationNeverResurrectsStaleKey();
    void explicitClearAfterFailedReadSurvivesRestart();
    void migrationRequiresVerifiedWrite();
    void failedLegacyMigrationStaysSecure();
    void endpointChangesGateRequests();
    void partiallyMigratedEndpointsAreNotMixed();
    void followCursorAndDefaultShortcutsRoundTrip();
    void newerConfigVersionIsTolerated();
    void windowGeometryIsClampedToSharedBounds();
    void visionCapabilitiesPersistAcrossRestart();

private:
    static QString configPath()
    {
        return QDir(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation))
            .filePath(QStringLiteral("config.json"));
    }
    static QJsonObject readConfig()
    {
        QFile file(configPath());
        if (!file.open(QIODevice::ReadOnly)) {
            return {};
        }
        return QJsonDocument::fromJson(file.readAll()).object();
    }
    static void writeConfig(const QByteArray& json)
    {
        QDir().mkpath(QFileInfo(configPath()).absolutePath());
        QFile file(configPath());
        if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            file.write(json);
            file.close();
        }
    }
};

void TestSetting::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
}

void TestSetting::init()
{
    QFile::remove(configPath());
}

void TestSetting::defaultsForFreshConfig()
{
    Setting setting;
    QCOMPARE(setting.targetLanguage(), QString());
    QCOMPARE(setting.shortCut(), QStringLiteral("Alt+E"));
    QCOMPARE(setting.screenshotShortCut(), QStringLiteral("Alt+D"));
    QCOMPARE(setting.extractTextShortCut(), QStringLiteral("Alt+F"));
}

void TestSetting::shortcutsAndSettingsSizeRoundTrip()
{
    writeConfig(R"({"shortCut":"Alt+F","screenshotShortCut":"","settingsWindowWidth":20})");
    Setting setting;
    QCOMPARE(setting.shortCut(), QStringLiteral("Alt+F"));
    QVERIFY(setting.screenshotShortCut().isEmpty());
    QVERIFY(setting.extractTextShortCut().isEmpty()); // don't steal Alt+F
    QCOMPARE(setting.settingsWindowWidth(), 0);
    setting.extractTextShortCut("Ctrl+F8");
    setting.settingsWindowWidth(680);
    setting.settingsWindowHeight(730);
    setting.updateConfig();
    const Setting loaded;
    QVERIFY(loaded.screenshotShortCut().isEmpty());
    QCOMPARE(loaded.extractTextShortCut(), QStringLiteral("Ctrl+F8"));
    QCOMPARE(loaded.settingsWindowWidth(), 680);
    QCOMPARE(loaded.settingsWindowHeight(), 730);
    QCOMPARE(loaded.windowWidth(), 0);
    QCOMPARE(loaded.windowHeight(), 0);
}

void TestSetting::targetLanguageRoundTrip()
{
    {
        Setting setting;
        setting.targetLanguage(QStringLiteral("Japanese"));
        setting.updateConfig();
    }
    {
        const Setting setting;
        QCOMPARE(setting.targetLanguage(), QStringLiteral("Japanese"));
    }
}

void TestSetting::unknownLanguageNameIsPreserved()
{
    // Unknown language names are preserved verbatim (the QML language list
    // owns the fallback), but the value must round-trip as stored.
    QDir().mkpath(QFileInfo(configPath()).absolutePath());
    {
        QFile file(configPath());
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        file.write(R"({"configVersion": 2, "targetLanguage": "Klingon"})");
    }
    {
        const Setting setting;
        QCOMPARE(setting.targetLanguage(), QStringLiteral("Klingon"));
    }
}

void TestSetting::secretStoreWinsOverConfigPlaintext()
{
    writeConfig(R"({"configVersion": 2, "openaiApiKey": "sk-plain"})");

    auto fake = std::make_unique<FakeSecretStore>();
    fake->values.insert(QStringLiteral("openaiApiKey"), QStringLiteral("sk-store"));
    FakeSecretStore* store = fake.get();

    const Setting setting(nullptr, std::move(fake));
    // The keychain value wins over the config plaintext.
    QCOMPARE(setting.openaiApiKey(), QStringLiteral("sk-store"));
    QVERIFY(!store->values.key(QStringLiteral("sk-store")).isEmpty());
    QVERIFY(!store->values.contains(QStringLiteral("openaiApiKey")));
    QVERIFY(readConfig().value("openaiApiKey").toString().isEmpty());
    // A stale global slot reintroduced by an older client no longer wins.
    store->values.insert(QStringLiteral("openaiApiKey"), QStringLiteral("different"));
    auto next = std::make_unique<FakeSecretStore>();
    next->values = store->values;
    const Setting restarted(nullptr, std::move(next));
    QCOMPARE(restarted.apiKey(), QStringLiteral("sk-store"));
}

void TestSetting::plaintextKeyMigratedAndCleared()
{
    writeConfig(R"({"configVersion": 2, "openaiApiKey": "sk-plain"})");

    auto fake = std::make_unique<FakeSecretStore>();
    FakeSecretStore* store = fake.get();

    const Setting setting(nullptr, std::move(fake));
    QCOMPARE(setting.openaiApiKey(), QStringLiteral("sk-plain"));
    // Migrated into the store …
    QVERIFY(!store->values.key(QStringLiteral("sk-plain")).isEmpty());
    // … and the constructor's re-save dropped the plaintext from the file.
    const QJsonObject obj = readConfig();
    QCOMPARE(obj.value(QStringLiteral("openaiApiKey")).toString(), QString());
    QCOMPARE(obj.value(QStringLiteral("openaiApiKeyInSecretStore")).toBool(), true);
}

void TestSetting::saveWritesStoreAndDropsPlaintext()
{
    auto fake = std::make_unique<FakeSecretStore>();
    FakeSecretStore* store = fake.get();

    QHash<QString, QString> storedValues;
    {
        Setting setting(nullptr, std::move(fake));
        setting.openaiApiKey(QStringLiteral("sk-new"));
        setting.updateConfig();
        QCOMPARE(readConfig().value(QStringLiteral("openaiApiKey")).toString(), QString());
        QVERIFY(!store->values.key(QStringLiteral("sk-new")).isEmpty());
        // The store is owned by Setting; snapshot before it is destroyed.
        storedValues = store->values;
    }
    {
        // Reload through an identical (still-populated) fake store.
        auto fake2 = std::make_unique<FakeSecretStore>();
        fake2->values = storedValues;
        const Setting reloaded(nullptr, std::move(fake2));
        QCOMPARE(reloaded.openaiApiKey(), QStringLiteral("sk-new"));
    }
}

void TestSetting::unavailableStoreKeepsPlaintext()
{
    auto fake = std::make_unique<FakeSecretStore>();
    fake->available = false;

    {
        Setting setting(nullptr, std::move(fake));
        setting.openaiApiKey(QStringLiteral("sk-plain"));
        setting.updateConfig();
    }
    // No usable backend → legacy plaintext round-trip, marker stays false.
    const QJsonObject obj = readConfig();
    QCOMPARE(obj.value(QStringLiteral("openaiApiKey")).toString(), QStringLiteral("sk-plain"));
    QCOMPARE(obj.value(QStringLiteral("openaiApiKeyInSecretStore")).toBool(), false);

    auto fake2 = std::make_unique<FakeSecretStore>();
    fake2->available = false;
    const Setting reloaded(nullptr, std::move(fake2));
    QCOMPARE(reloaded.openaiApiKey(), QStringLiteral("sk-plain"));
}

void TestSetting::emptyKeyRemovesFromStore()
{
    // A config file must exist so the constructor takes the loadConfig path
    // (otherwise it starts from defaults and saves immediately).
    writeConfig(R"({"configVersion": 2})");

    auto fake = std::make_unique<FakeSecretStore>();
    fake->values.insert(QStringLiteral("openaiApiKey"), QStringLiteral("sk-old"));
    FakeSecretStore* store = fake.get();

    Setting setting(nullptr, std::move(fake));
    QCOMPARE(setting.openaiApiKey(), QStringLiteral("sk-old"));

    setting.openaiApiKey(QString());
    setting.updateConfig();
    QVERIFY(store->values.isEmpty());
    QCOMPARE(readConfig().value(QStringLiteral("openaiApiKey")).toString(), QString());
}

void TestSetting::unchangedKeySkipsKeychainWrite()
{
    auto fake = std::make_unique<FakeSecretStore>();
    FakeSecretStore* store = fake.get();
    Setting setting(nullptr, std::move(fake));

    setting.openaiApiKey(QStringLiteral("sk-stable"));
    setting.updateConfig();
    QCOMPARE(store->writeCount, 1);

    // Language/geometry edits all funnel through updateConfig(); none of them
    // may re-write an unchanged secret.
    for (int i = 0; i < 5; ++i) {
        setting.targetLanguage(QStringLiteral("English"));
        setting.updateConfig();
        setting.windowWidth(900 + i);
        setting.updateConfig();
    }
    QCOMPARE(store->writeCount, 1);
    QCOMPARE(store->removeCount, 0);
    QVERIFY(setting.apiKeyStoredSecurely());
}

void TestSetting::failedKeychainWriteIsRetriedOnNextSave()
{
    auto fake = std::make_unique<FakeSecretStore>();
    FakeSecretStore* store = fake.get();
    Setting setting(nullptr, std::move(fake));

    // Store becomes unavailable mid-session: the key falls back to plaintext,
    // is not marked as stored, and is retried (not silently skipped) later.
    store->available = false;
    setting.openaiApiKey(QStringLiteral("sk-retry"));
    setting.updateConfig();
    QVERIFY(!setting.apiKeyStoredSecurely());
    QCOMPARE(readConfig().value(QStringLiteral("openaiApiKey")).toString(), QStringLiteral("sk-retry"));

    store->available = true;
    setting.updateConfig();
    QVERIFY(setting.apiKeyStoredSecurely());
    QVERIFY(!store->values.key(QStringLiteral("sk-retry")).isEmpty());
    QCOMPARE(readConfig().value(QStringLiteral("openaiApiKey")).toString(), QString());
}

void TestSetting::legacyTopLevelKeysAreMigrated()
{
    // Pre-per-provider config (no configVersion): the top-level keys belong to
    // the OpenAI-compatible provider and must be lifted on load.
    writeConfig(R"({
        "provider": "openai",
        "apiServer": "https://legacy.example.com",
        "apiKey": "sk-legacy",
        "model": "legacy-model"
    })");

    const Setting setting;
    QCOMPARE(setting.openaiApiServer(), QStringLiteral("https://legacy.example.com"));
    QCOMPARE(setting.openaiApiKey(), QStringLiteral("sk-legacy"));
    QCOMPARE(setting.openaiModel(), QStringLiteral("legacy-model"));
    // Version-2 keys win over the legacy leftovers.
    QCOMPARE(setting.apiServer(), QStringLiteral("https://legacy.example.com"));
}

void TestSetting::readFailurePreservesStoredKey()
{
    auto fake = std::make_unique<FakeSecretStore>();
    auto* store = fake.get();
    Setting setting(nullptr, std::move(fake));
    setting.openaiApiKey("stored-key");
    setting.updateConfig();
    QVERIFY(setting.loadConfig()); // Previously read successfully.
    store->failRead = true;
    QVERIFY(setting.loadConfig());
    QVERIFY(setting.apiKeyReadFailed());
    setting.targetLanguage("Japanese");
    setting.updateConfig();
    QVERIFY(readConfig().value("openaiApiKeyInSecretStore").toBool());
    QVERIFY(readConfig().value("openaiApiKey").toString().isEmpty());
    QCOMPARE(store->writeCount, 1);
    QCOMPARE(store->removeCount, 0);

    auto recovered = std::make_unique<FakeSecretStore>();
    recovered->values = store->values;
    const Setting restarted(nullptr, std::move(recovered));
    QCOMPARE(restarted.apiKey(), QStringLiteral("stored-key"));
    QCOMPARE(restarted.targetLanguage(), QStringLiteral("Japanese"));
}

void TestSetting::unreadableLegacyKeyPreservesBinding()
{
    writeConfig(R"({"openaiApiServer":"https://before.example","configVersion":2})");
    auto fake = std::make_unique<FakeSecretStore>();
    fake->values.insert("openaiApiKey", "before-key");
    fake->failRead = true;
    auto* store = fake.get();
    Setting setting(nullptr, std::move(fake));
    setting.openaiApiServer("https://after.example");
    setting.updateConfig();
    QCOMPARE(store->writeCount, 0);
    QCOMPARE(store->removeCount, 0);

    auto recovered = std::make_unique<FakeSecretStore>();
    recovered->values = store->values;
    Setting restarted(nullptr, std::move(recovered));
    QVERIFY(restarted.apiKey().isEmpty());
    restarted.openaiApiServer("https://before.example:443/models");
    QCOMPARE(restarted.apiKey(), QStringLiteral("before-key"));
}

void TestSetting::failedRotationNeverResurrectsStaleKey()
{
    auto fake = std::make_unique<FakeSecretStore>();
    auto* store = fake.get();
    Setting setting(nullptr, std::move(fake));
    setting.openaiApiKey("obsolete");
    setting.updateConfig();

    store->failWrite = true;
    setting.openaiApiKey("replacement");
    setting.updateConfig();
    QVERIFY(!store->values.key(QStringLiteral("obsolete")).isEmpty());
    QCOMPARE(readConfig().value("openaiApiKey").toString(), QStringLiteral("replacement"));

    auto second = std::make_unique<FakeSecretStore>();
    second->values = store->values;
    second->failWrite = true;
    auto* recovered = second.get();
    Setting restarted(nullptr, std::move(second));
    QCOMPARE(restarted.apiKey(), QStringLiteral("replacement"));
    QVERIFY(!restarted.apiKeyStoredSecurely());
    recovered->failWrite = false;
    restarted.updateConfig();
    QVERIFY(restarted.apiKeyStoredSecurely());
    QVERIFY(readConfig().value("openaiApiKey").toString().isEmpty());
    QVERIFY(restarted.loadConfig());
    QCOMPARE(restarted.apiKey(), QStringLiteral("replacement"));
}

void TestSetting::explicitClearAfterFailedReadSurvivesRestart()
{
    writeConfig(R"({"configVersion":2,"openaiApiKeyInSecretStore":true})");
    auto fake = std::make_unique<FakeSecretStore>();
    fake->values.insert("openaiApiKey", "revoked");
    fake->failRead = true;
    fake->failRemove = true;
    auto* store = fake.get();
    Setting setting(nullptr, std::move(fake));
    QVERIFY(setting.apiKeyReadFailed());
    QVERIFY(setting.openaiApiKey().isEmpty());
    // Exercise the Q_PROPERTY write, exactly as the UI clears an already
    // blank field after a cold-start read failure.
    QVERIFY(setting.setProperty("openaiApiKey", QString()));
    setting.updateConfig();
    QCOMPARE(store->removeCount, 1);
    QCOMPARE(store->values.value("openaiApiKey"), QStringLiteral("revoked"));

    auto second = std::make_unique<FakeSecretStore>();
    second->values = store->values;
    second->failRemove = true;
    auto* recovered = second.get();
    Setting restarted(nullptr, std::move(second));
    QVERIFY(restarted.apiKey().isEmpty());
    QVERIFY(!restarted.apiKeyReadFailed());
    QCOMPARE(recovered->readCount, 0);
    recovered->failRemove = false;
    restarted.updateConfig();
    QVERIFY(recovered->values.isEmpty());
    QVERIFY(restarted.loadConfig());
    QVERIFY(restarted.apiKey().isEmpty());
}

void TestSetting::migrationRequiresVerifiedWrite()
{
    writeConfig(R"({"configVersion":2,"openaiApiKeyInSecretStore":false,"openaiApiKey":"preferred"})");
    auto fake = std::make_unique<FakeSecretStore>();
    fake->values.insert("openaiApiKey", "stale");
    fake->discardWrite = true; // Reports success but read-back differs.
    auto* store = fake.get();
    Setting setting(nullptr, std::move(fake));
    QCOMPARE(setting.apiKey(), QStringLiteral("preferred"));
    QVERIFY(!setting.apiKeyStoredSecurely());
    QCOMPARE(readConfig().value("openaiApiKey").toString(), QStringLiteral("preferred"));
    store->discardWrite = false;
    setting.updateConfig();
    QVERIFY(setting.apiKeyStoredSecurely());
    QVERIFY(readConfig().value("openaiApiKey").toString().isEmpty());
}

void TestSetting::failedLegacyMigrationStaysSecure()
{
    writeConfig(R"({"configVersion":2,"openaiApiKeyInSecretStore":true})");
    auto fake = std::make_unique<FakeSecretStore>();
    fake->values.insert("openaiApiKey", "secure-original");
    fake->failWrite = true;
    auto* store = fake.get();
    Setting setting(nullptr, std::move(fake));
    setting.updateConfig();
    QCOMPARE(setting.apiKey(), QStringLiteral("secure-original"));
    QVERIFY(setting.apiKeyStoredSecurely());
    QCOMPARE(store->values.value("openaiApiKey"), QStringLiteral("secure-original"));
    QVERIFY(readConfig().value("openaiApiKey").toString().isEmpty());
    QVERIFY(readConfig().value("openaiApiKeyInSecretStore").toBool());

    auto next = std::make_unique<FakeSecretStore>();
    next->values = store->values;
    const Setting restarted(nullptr, std::move(next));
    QCOMPARE(restarted.apiKey(), QStringLiteral("secure-original"));
    QVERIFY(restarted.apiKeyStoredSecurely());
}

void TestSetting::endpointChangesGateRequests()
{
    auto fake = std::make_unique<FakeSecretStore>();
    auto* store = fake.get();
    Setting setting(nullptr, std::move(fake));
    setting.openaiApiServer("https://Custom.Example/v1");
    setting.openaiApiKey("  key-for-custom  ");
    setting.updateConfig();
    setting.openaiApiServer("https://custom.example:443/anything?x=y");
    QCOMPARE(setting.apiKey(), QStringLiteral("key-for-custom"));
    setting.applyProviderConfig("ollama");
    QVERIFY(setting.apiKey().isEmpty());
    setting.applyProviderConfig("openai");
    QCOMPARE(setting.apiKey(), QStringLiteral("key-for-custom"));

    const QStringList mismatches{ "http://custom.example:443", "https://custom.example:444", "https://new.example",
                                   "https://custom.example@new.example", "relative/path", "" };
    for (const auto& address : mismatches) {
        setting.openaiApiServer(address);
        QVERIFY(setting.apiKey().isEmpty());
        QVERIFY(setting.openaiApiKey().isEmpty());
        setting.updateConfig();
    }
    QCOMPARE(setting.apiServer(), setting.defaultOpenAiApiServer()); // fallback, but no key
    QCOMPARE(store->writeCount, 1);
    QCOMPARE(store->removeCount, 0);
    QVERIFY(setting.loadConfig());
    QVERIFY(setting.apiKey().isEmpty());
    setting.openaiApiServer("https://custom.example");
    QCOMPARE(setting.apiKey(), QStringLiteral("key-for-custom"));

    setting.openaiApiServer("https://new.example");
    setting.openaiApiKey("key-for-new");
    setting.updateConfig();
    QVERIFY(setting.loadConfig());
    QCOMPARE(setting.apiKey(), QStringLiteral("key-for-new"));
    setting.openaiApiServer("https://custom.example");
    QVERIFY(setting.apiKey().isEmpty());
    QVERIFY(store->values.key(QStringLiteral("key-for-custom")).isEmpty());
}

void TestSetting::partiallyMigratedEndpointsAreNotMixed()
{
    writeConfig(R"({"apiServer":"http://legacy.example", "apiKey":"old-key", "openaiApiServer":"https://new.example"})");
    Setting setting(nullptr, nullptr);
    QCOMPARE(setting.apiServer(), QStringLiteral("https://new.example"));
    QVERIFY(setting.apiKey().isEmpty());
    QVERIFY(!readConfig().contains("apiKey"));
    setting.openaiApiServer("http://legacy.example:80/v1");
    QCOMPARE(setting.apiKey(), QStringLiteral("old-key"));
}

void TestSetting::newerConfigVersionIsTolerated()
{
    // A config written by a future release must still load (forward compatible
    // for the keys this version knows about) instead of being discarded.
    writeConfig(R"({"configVersion": 99, "openaiModel": "future-model", "ollamaModel": "llama3"})");

    const Setting setting;
    QCOMPARE(setting.openaiModel(), QStringLiteral("future-model"));
    QCOMPARE(setting.ollamaModel(), QStringLiteral("llama3"));
}

void TestSetting::windowGeometryIsClampedToSharedBounds()
{
    // Values below the minimum / above the maximum are treated as "not set".
    writeConfig(R"({"configVersion": 2, "windowWidth": 100, "windowHeight": 100000})");
    {
        const Setting setting;
        QCOMPARE(setting.windowWidth(), 0);
        QCOMPARE(setting.windowHeight(), 0);
    }

    writeConfig(R"({"configVersion": 2, "windowWidth": 800, "windowHeight": 900})");
    {
        const Setting setting;
        QCOMPARE(setting.windowWidth(), 800);
        QCOMPARE(setting.windowHeight(), 900);
        // QML sizes itself from these; they must stay inside the clamps.
        QVERIFY(setting.defaultWindowWidth() >= setting.minWindowWidth());
        QVERIFY(setting.defaultWindowWidth() <= setting.maxWindowWidth());
        QVERIFY(setting.defaultWindowHeight() >= setting.minWindowHeight());
        QVERIFY(setting.defaultWindowHeight() <= setting.maxWindowHeight());
    }
}

void TestSetting::visionCapabilitiesPersistAcrossRestart()
{
    {
        Setting setting;
        setting.applyProviderConfig(QStringLiteral("openai"));
        setting.openaiApiServer(QStringLiteral("https://local.example/v1"));
        setting.openaiModel(QStringLiteral("LocalModel"));
        setting.screenshotTranslateMode(QStringLiteral("auto"));
        QCOMPARE(setting.visionModelStatus(), QStringLiteral("unknown"));
        QCOMPARE(setting.resolveScreenshotRoute(true), QStringLiteral("vision-or-ocr"));

        setting.recordVisionCapability(QStringLiteral("openai"), QStringLiteral("https://local.example/v1"),
                                       QStringLiteral("LocalModel"), false);
        QCOMPARE(setting.visionModelStatus(), QStringLiteral("confirmed-text-only"));
        QCOMPARE(setting.resolveScreenshotRoute(true), QStringLiteral("ocr"));
    }
    {
        Setting restarted;
        QCOMPARE(restarted.visionModelStatus(), QStringLiteral("confirmed-text-only"));
        QCOMPARE(restarted.resolveScreenshotRoute(true), QStringLiteral("ocr"));

        restarted.recordVisionCapability(QStringLiteral("openai"), QStringLiteral("https://local.example/v1"),
                                         QStringLiteral("LocalModel"), true);
        QCOMPARE(restarted.visionModelStatus(), QStringLiteral("confirmed-vision"));
        QCOMPARE(restarted.resolveScreenshotRoute(true), QStringLiteral("vision-or-ocr"));

        // Equivalent server URL variants (with or without /v1) hit the same entry.
        restarted.openaiApiServer(QStringLiteral("https://local.example"));
        QCOMPARE(restarted.visionModelStatus(), QStringLiteral("confirmed-vision"));

        // Scoped clear removes only the active provider/server entries.
        restarted.recordVisionCapability(QStringLiteral("ollama"), QStringLiteral("http://127.0.0.1:11434"),
                                         QStringLiteral("OllamaModel"), false);
        restarted.clearVisionCapabilitiesForActiveServer();
        QCOMPARE(restarted.visionModelStatus(), QStringLiteral("unknown"));
        restarted.applyProviderConfig(QStringLiteral("ollama"));
        restarted.ollamaApiServer(QStringLiteral("http://127.0.0.1:11434"));
        restarted.ollamaModel(QStringLiteral("OllamaModel"));
        QCOMPARE(restarted.visionModelStatus(), QStringLiteral("confirmed-text-only"));

        restarted.clearVisionCapabilities();
        QCOMPARE(restarted.visionModelStatus(), QStringLiteral("unknown"));
    }
    {
        const Setting afterClear;
        QCOMPARE(afterClear.visionModelStatus(), QStringLiteral("unknown"));
        QCOMPARE(afterClear.resolveScreenshotRoute(true), QStringLiteral("vision-or-ocr"));
    }
}

void TestSetting::followCursorAndDefaultShortcutsRoundTrip()
{
    {
        Setting setting;
        QVERIFY(!setting.followCursor());
        QVERIFY(!setting.hasWindowPosition());
        QVERIFY(!setting.windowPinned());
        QVERIFY(setting.ocrAutoCopy());
        QCOMPARE(setting.defaultShortCut(), QStringLiteral("Alt+E"));
        QCOMPARE(setting.defaultScreenshotShortCut(), QStringLiteral("Alt+D"));
        QCOMPARE(setting.defaultExtractTextShortCut(), QStringLiteral("Alt+F"));
        setting.followCursor(true);
        setting.windowPinned(true);
        setting.ocrAutoCopy(false);
        setting.windowX(0);
        setting.windowY(145);
        setting.hasWindowPosition(true);
        setting.updateConfig();
    }
    {
        const Setting restarted;
        QVERIFY(restarted.followCursor());
        QVERIFY(restarted.windowPinned());
        QVERIFY(!restarted.ocrAutoCopy());
        QVERIFY(restarted.hasWindowPosition());
        QCOMPARE(restarted.windowX(), 0);
        QCOMPARE(restarted.windowY(), 145);
    }
}

QTEST_MAIN(TestSetting)
#include "tst_setting.moc"
