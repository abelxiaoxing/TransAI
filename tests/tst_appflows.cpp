#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QInputMethodEvent>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickView>
#include <QStandardPaths>
#include <QUuid>
#include <QtTest>
#include <utility>

#include "ScriptedHttpServer.h"
#include "app/AutoStartManager.h"
#include "app/ClipboardHelper.h"
#include "app/ScreenshotPreviewProvider.h"
#include "app/TranslationHistory.h"
#include "ocr/OcrEngine.h"
#include "providers/ModelDiscoveryService.h"
#include "settings/Setting.h"
#include "translation/TranslationService.h"
#include "update/UpdateService.h"
#include "vision/VisionTranslationService.h"

namespace {
QString profile() { return QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation); }
QString url(const FakeChatServer& server) { return QStringLiteral("http://127.0.0.1:%1").arg(server.port()); }

ScriptedResponse answer(const QString& text, const QString& finish = QStringLiteral("stop"))
{
    const QJsonObject choice{{"delta", QJsonObject{{"content", text}}}, {"finish_reason", finish}};
    const QJsonDocument doc(QJsonObject{{"choices", QJsonArray{choice}}});
    return {200, "OK", "text/event-stream", "data: " + doc.toJson(QJsonDocument::Compact) + "\n\ndata: [DONE]\n\n"};
}

// Inspect the actual visible controls, including the window's popup overlay.
QQuickItem* withText(QQuickItem* item, const QString& text)
{
    if (!item || !item->isVisible()) return nullptr;
    if (item->property("text") == text) return item;
    for (auto* child : item->childItems()) {
        if (auto* match = withText(child, text)) return match;
    }
    return nullptr;
}

class FakeOcrEngine : public OcrEngine {
public:
    QStringList outputs;
    int recognizeCalls = 0;
    int jobId = 0;

    bool isAvailable() override { return true; }
    void recognize(const QImage&) override {
        ++recognizeCalls;
        const int id = ++jobId;
        const QString text = outputs.isEmpty() ? QStringLiteral("ocr text") : outputs.takeFirst();
        QTimer::singleShot(0, this, [this, id, text]() {
            if (id == jobId) {
                emit recognized(text);
            }
        });
    }
    void cancel() override { ++jobId; }
};

class Page {
public:
    Setting setting;
    AutoStartManager autoStartManager;
    UpdateService updateService{&setting};
    TranslationHistory history;
    ScreenshotPreviewStore images;
    ClipboardHelper clipboard;
    std::unique_ptr<OcrEngine> ocr = createUnavailableOcrEngine();
    QQuickView view;

    Page(std::unique_ptr<OcrEngine> customOcr = {}) {
        if (customOcr) {
            ocr = std::move(customOcr);
        }
        auto* ctx = view.rootContext();
        ctx->setContextProperty("setting", &setting);
        ctx->setContextProperty("autoStartManager", &autoStartManager);
        ctx->setContextProperty("updateService", &updateService);
        ctx->setContextProperty("translationHistory", &history);
        ctx->setContextProperty("screenshotPreview", &images);
        ctx->setContextProperty("clipboard", &clipboard);
        ctx->setContextProperty("ocrEngine", ocr.get());
        view.engine()->addImageProvider("transai-screenshot", new ScreenshotPreviewProvider(&images));
        view.setResizeMode(QQuickView::SizeRootObjectToView);
        view.resize(480, 720);
    }
    void open(const QString& component) {
        view.setSource(QUrl("qrc:/qml/" + component + ".qml"));
        view.show();
        QVERIFY2(view.status() == QQuickView::Ready, qPrintable(view.errors().value(0).toString()));
        QVERIFY(QTest::qWaitForWindowExposed(&view));
    }
    void openTranslator(const FakeChatServer& server,
                        const QString& model = QStringLiteral("test-model"),
                        const QString& screenshotMode = QStringLiteral("vision")) {
        setting.applyProviderConfig("ollama");
        setting.ollamaModel(model);
        setting.ollamaApiServer(url(server));
        setting.screenshotTranslateMode(screenshotMode);
        setting.targetLanguage("English");
        setting.displayLanguage("en");
        open("AppView");
    }
    QQuickItem* root() const { return view.rootObject(); }
    QQuickItem* text(const QString& value) const { return withText(view.contentItem(), value); }
    void click(QQuickItem* item) {
        QVERIFY(item);
        const QPoint p = item->mapToScene(item->boundingRect().center()).toPoint();
        QTest::mouseClick(&view, Qt::LeftButton, Qt::NoModifier, p);
    }
    void enter(QQuickItem* item, const QString& value) {
        QVERIFY(item);
        item->forceActiveFocus();
        QVERIFY(QMetaObject::invokeMethod(item, "selectAll"));
        QInputMethodEvent edit;
        edit.setCommitString(value);
        QCoreApplication::sendEvent(item, &edit);
        QCOMPARE(item->property("text").toString(), value);
    }
};
} // namespace

class TestAppFlows : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setApplicationName("TransAI-flow-" + QUuid::createUuid().toString(QUuid::WithoutBraces));
        qmlRegisterType<TranslationService>("TransAI", 1, 0, "TranslationService");
        qmlRegisterType<VisionTranslationService>("TransAI", 1, 0, "VisionTranslationService");
        qmlRegisterType<ModelDiscoveryService>("TransAI", 1, 0, "ModelDiscoveryService");
    }
    void cleanup() { QVERIFY(QDir(profile()).removeRecursively()); }

    void cachedSelectionSupersedesStream() {
        FakeChatServer server;
        QVERIFY(server.start());
        server.responses << ScriptedResponse{200, "OK", "text/event-stream", {}, true};
        Page page;
        page.openTranslator(server);
        page.history.addEntry("text", "B", "cached B", "English");
        QVERIFY(QMetaObject::invokeMethod(page.root(), "translateSelection", Q_ARG(QVariant, "A")));
        QTRY_COMPARE(server.receivedBodies.size(), 1);
        QVERIFY(QMetaObject::invokeMethod(page.root(), "translateSelection", Q_ARG(QVariant, "B")));
        server.finishPending(answer("late A"));
        QTRY_VERIFY(page.text("From history"));
        QVERIFY(page.text("cached B"));
        QVERIFY(!page.root()->property("statusBusy").toBool());
        QVERIFY(!page.text("late A"));
        QCOMPARE(server.receivedBodies.size(), 1);
        QCOMPARE(TranslationHistory().findCachedResult("B", "English"), QStringLiteral("cached B"));
        QCOMPARE(TranslationHistory().entries().size(), 1);
    }

    void translateButtonResubmitsVisibleImage_data() {
        QTest::addColumn<bool>("keyboard");
        QTest::newRow("button") << false;
        QTest::newRow("shortcut") << true;
    }

    void translateButtonResubmitsVisibleImage() {
        QFETCH(bool, keyboard);
        FakeChatServer server;
        QVERIFY(server.start());
        server.responses << answer("first image") << answer("second image") << answer("draft translation");
        Page page;
        page.openTranslator(server);
        const QString draft = "unsent private draft";
        page.root()->setProperty("inputText", draft);
        QImage image(1200, 360, QImage::Format_RGB32);
        image.fill(Qt::red);
        QVERIFY(QMetaObject::invokeMethod(page.root(), "startScreenshotTranslation", Q_ARG(QVariant, image)));
        QTRY_VERIFY(page.text("first image"));
        QVERIFY(!page.text(draft));
        auto* preview = qobject_cast<QQuickItem*>(qmlContext(page.root())->objectForName("screenshotPreviewImage"));
        QVERIFY(preview && preview->isVisible());
        const QPoint center = preview->mapToScene(preview->boundingRect().center()).toPoint();
        QTRY_VERIFY([&] { const QImage frame = page.view.grabWindow();
            return !frame.isNull() && frame.pixelColor(center * frame.devicePixelRatio()).red() > 240
                && frame.pixelColor(center * frame.devicePixelRatio()).green() < 20; }());
        if (keyboard) {
            page.view.requestActivate();
            QVERIFY(QTest::qWaitForWindowActive(&page.view));
            QTest::keyClick(&page.view, Qt::Key_Return, Qt::ControlModifier);
        } else {
            page.click(qobject_cast<QQuickItem*>(qmlContext(page.root())->objectForName("transBtn")));
        }
        QTRY_VERIFY(page.text("second image"));
        QCOMPARE(server.receivedBodies.size(), 2);
        QVERIFY(server.receivedBodies[1].contains("data:image/jpeg;base64,"));
        QCOMPARE(server.receivedBodies[1], server.receivedBodies[0]);
        QVERIFY(!server.receivedBodies[1].contains(draft.toUtf8()));
        page.click(preview);
        QTRY_VERIFY(page.text(draft));
        page.click(qobject_cast<QQuickItem*>(qmlContext(page.root())->objectForName("transBtn")));
        QTRY_VERIFY(page.text("draft translation"));
        QVERIFY(server.receivedBodies.last().contains(draft.toUtf8()));
    }

    void partialResultIsVisibleButNotCached() {
        FakeChatServer server;
        QVERIFY(server.start());
        server.responses << answer("partial translation", "length") << answer("complete translation");
        Page page;
        page.openTranslator(server);
        QVERIFY(QMetaObject::invokeMethod(page.root(), "translateSelection", Q_ARG(QVariant, "long input")));
        QTRY_VERIFY(page.text("Incomplete"));
        QVERIFY(page.text("partial translation"));
        QVERIFY(page.text("Translation incomplete: the model reached its output limit"));
        QVERIFY(page.history.entries().isEmpty());
        QVERIFY(QMetaObject::invokeMethod(page.root(), "startTrans"));
        QTRY_VERIFY(page.text("complete translation"));
        QCOMPARE(TranslationHistory().findCachedResult("long input", "English"), QStringLiteral("complete translation"));
    }

    void failedHistoryClearRemainsVisibleAndRetryable() {
        FakeChatServer server;
        Page page;
        page.openTranslator(server);
        page.history.addEntry("text", "sensitive source", "saved translation", "English");
        const QString path = QDir(profile()).filePath("translation-history.json");
        const QString backup = path + ".keep";
        QVERIFY(QFile::rename(path, backup));
        QVERIFY(QDir().mkdir(path));
        page.click(page.text("History"));
        // The label is visible as soon as enter starts, but the Material
        // popup is still scaling and moving its hit targets until opened.
        auto *popup = qmlContext(page.root())->objectForName(QStringLiteral("historyPopup"));
        QVERIFY(popup);
        QTRY_VERIFY(popup->property("opened").toBool());
        QTRY_VERIFY(page.text("Clear"));
        page.click(page.text("Clear"));
        QTRY_VERIFY(page.text("Could not clear history. Check disk space and file permissions."));
        QVERIFY(page.text("sensitive source"));
        QVERIFY(QDir().rmdir(path));
        QVERIFY(QFile::rename(backup, path));
        page.click(page.text("Clear"));
        QTRY_VERIFY(page.text("No history yet"));
        QVERIFY(TranslationHistory().entries().isEmpty());
    }

    void authenticatedRedirects_data() {
        QTest::addColumn<QString>("service");
        QTest::addColumn<bool>("sameOrigin");
        for (const QString& name : {QStringLiteral("models"), QStringLiteral("text"), QStringLiteral("vision")}) {
            QTest::newRow(qPrintable(name + "-same-origin")) << name << true;
            QTest::newRow(qPrintable(name + "-other-origin")) << name << false;
        }
    }

    void authenticatedRedirects() {
        QFETCH(QString, service);
        QFETCH(bool, sameOrigin);
        FakeChatServer origin, other;
        QVERIFY(origin.start());
        QVERIFY(other.start());
        const QString key = QStringLiteral("test-token-for-this-origin");
        ScriptedResponse redirect;
        redirect.statusCode = 307;
        redirect.reason = "Temporary Redirect";
        redirect.redirectLocation = (url(sameOrigin ? origin : other) + "/relocated").toUtf8();
        const ScriptedResponse success = service == "models"
            ? ScriptedResponse{200, "OK", "application/json", R"({"data":[{"id":"test-model"}]})"}
            : answer("translated");
        origin.responses << redirect << success;
        other.responses << success;

        if (service == "models") {
            ModelDiscoveryService discovery;
            discovery.detectModels(url(origin), key, "openai");
            QTRY_VERIFY(!discovery.isDetecting());
            QCOMPARE(discovery.availableModels().contains("test-model"), sameOrigin);
            QCOMPARE(discovery.error().isEmpty(), sameOrigin);
        } else {
            TranslationService text;
            VisionTranslationService vision;
            StreamingChatClient* client = service == "text" ? static_cast<StreamingChatClient*>(&text) : &vision;
            QSignalSpy ok(client, &StreamingChatClient::translationFinished);
            QSignalSpy failed(client, &StreamingChatClient::translationFailed);
            if (service == "text") {
                text.translate("private source", "English", "openai", url(origin), key, "test-model");
            } else {
                QImage image(24, 24, QImage::Format_RGB32);
                image.fill(Qt::blue);
                vision.translateImage(image, "English", "openai", url(origin), key, "test-model", 1600, 85);
            }
            QTRY_COMPARE(ok.size() + failed.size(), 1);
            QCOMPARE(!ok.isEmpty(), sameOrigin);
            if (sameOrigin) QCOMPARE(ok.first().first().toString(), QStringLiteral("translated"));
        }
        QCOMPARE(origin.receivedHeaders.size(), sameOrigin ? 2 : 1);
        for (const auto& h : std::as_const(origin.receivedHeaders)) QVERIFY(h.contains("Bearer " + key.toUtf8()));
        QVERIFY(other.receivedHeaders.isEmpty());
    }

    void editingServerNeverSendsThePreviousKey() {
        FakeChatServer a, b;
        QVERIFY(a.start());
        QVERIFY(b.start());
        const ScriptedResponse models{200, "OK", "application/json", R"({"data":[{"id":"test-model"}]})"};
        a.responses << models;
        b.responses << models << models;
        const QString oldKey = "test-token-for-first-origin";
        const QString newKey = "test-token-for-second-origin";
        QVERIFY(QDir().mkpath(profile()));
        QFile config(QDir(profile()).filePath("config.json"));
        QVERIFY(config.open(QIODevice::WriteOnly));
        config.write(QJsonDocument(QJsonObject{{"configVersion", 2}, {"openaiApiServer", url(a)},
                                              {"openaiApiKey", oldKey}, {"displayLanguage", "en"}}).toJson());
        config.close();
        Page page;
        page.open("SettingView");
        QVERIFY(QMetaObject::invokeMethod(page.root(), "reload"));
        QTRY_VERIFY(!a.receivedHeaders.isEmpty());
        QVERIFY(a.receivedHeaders.last().contains("Bearer " + oldKey.toUtf8()));
        auto* address = page.root()->findChild<QQuickItem*>("apiServerInput");
        auto* key = page.root()->findChild<QQuickItem*>("apiKeyInput");
        page.enter(address, url(b));
        QVERIFY(QMetaObject::invokeMethod(page.root(), "flushPendingSave"));
        QTest::qWait(850); // Beyond both save and model-discovery debounces.
        QVERIFY(key && key->property("text").toString().isEmpty());
        QVERIFY(page.setting.apiKey().isEmpty());
        for (const QByteArray& header : std::as_const(b.receivedHeaders)) QVERIFY(!header.contains(oldKey.toUtf8()));
        page.enter(key, newKey);
        QTRY_VERIFY_WITH_TIMEOUT(!b.receivedHeaders.isEmpty() && b.receivedHeaders.last().contains("Bearer " + newKey.toUtf8()), 3000);
        QCOMPARE(page.setting.apiKey(), newKey);
    }

    void autoModeProbesUnknownModelFallsBackToOcrAndCaches() {
        FakeChatServer server;
        QVERIFY(server.start());
        server.responses
            << ScriptedResponse{ 400, "Bad Request", "application/json",
                "{\"error\":{\"message\":\"Cannot handle image input: mmproj is not loaded\"}}", false }
            << answer("translated via ocr 1")
            << answer("translated via ocr 2");

        auto fakeOcr = std::make_unique<FakeOcrEngine>();
        fakeOcr->outputs << QStringLiteral("first ocr source") << QStringLiteral("second ocr source");
        FakeOcrEngine* ocrPtr = fakeOcr.get();

        Page page(std::move(fakeOcr));
        page.openTranslator(server, QStringLiteral("LocalModel"), QStringLiteral("auto"));

        QImage image(64, 48, QImage::Format_RGB32);
        image.fill(Qt::green);

        // 1st screenshot: probes vision, gets rejected, seamlessly falls back to OCR.
        QVERIFY(QMetaObject::invokeMethod(page.root(), "startScreenshotTranslation", Q_ARG(QVariant, image)));
        QTRY_VERIFY(page.text("translated via ocr 1"));
        QCOMPARE(ocrPtr->recognizeCalls, 1);
        QCOMPARE(server.receivedBodies.size(), 2);
        QVERIFY(server.receivedBodies[0].contains("data:image/jpeg;base64,"));
        QVERIFY(!server.receivedBodies[1].contains("data:image/jpeg;base64,"));
        QVERIFY(server.receivedBodies[1].contains("first ocr source"));
        QCOMPARE(page.setting.visionModelStatus("LocalModel"), QStringLiteral("confirmed-text-only"));

        // 2nd screenshot: learned capability skips vision probe completely.
        QVERIFY(QMetaObject::invokeMethod(page.root(), "startScreenshotTranslation", Q_ARG(QVariant, image)));
        QTRY_VERIFY(page.text("translated via ocr 2"));
        QCOMPARE(ocrPtr->recognizeCalls, 2);
        QCOMPARE(server.receivedBodies.size(), 3);
        QVERIFY(!server.receivedBodies[2].contains("data:image/jpeg;base64,"));
        QVERIFY(server.receivedBodies[2].contains("second ocr source"));

        // Learned capability is persisted across restarts.
        const Setting reloaded;
        QCOMPARE(reloaded.visionModelStatus("LocalModel"), QStringLiteral("confirmed-text-only"));
        QCOMPARE(reloaded.resolveScreenshotRoute(true), QStringLiteral("ocr"));
    }

    void autoModeProbesUnknownVisionModelAndCachesSuccess() {
        FakeChatServer server;
        QVERIFY(server.start());
        server.responses << answer("vision translated");

        auto fakeOcr = std::make_unique<FakeOcrEngine>();
        FakeOcrEngine* ocrPtr = fakeOcr.get();

        Page page(std::move(fakeOcr));
        page.openTranslator(server, QStringLiteral("LocalModel"), QStringLiteral("auto"));

        QImage image(64, 48, QImage::Format_RGB32);
        image.fill(Qt::blue);

        QVERIFY(QMetaObject::invokeMethod(page.root(), "startScreenshotTranslation", Q_ARG(QVariant, image)));
        QTRY_VERIFY(page.text("vision translated"));
        QCOMPARE(ocrPtr->recognizeCalls, 0);
        QCOMPARE(server.receivedBodies.size(), 1);
        QVERIFY(server.receivedBodies[0].contains("data:image/jpeg;base64,"));
        QCOMPARE(page.setting.visionModelStatus("LocalModel"), QStringLiteral("confirmed-vision"));

        const Setting reloaded;
        QCOMPARE(reloaded.visionModelStatus("LocalModel"), QStringLiteral("confirmed-vision"));
    }

    void autoModeDoesNotFallbackOnAuthError() {
        FakeChatServer server;
        QVERIFY(server.start());
        server.responses << ScriptedResponse{ 401, "Unauthorized", "application/json",
            "{\"error\":{\"message\":\"Invalid API key\"}}", false };

        auto fakeOcr = std::make_unique<FakeOcrEngine>();
        FakeOcrEngine* ocrPtr = fakeOcr.get();

        Page page(std::move(fakeOcr));
        page.openTranslator(server, QStringLiteral("LocalModel"), QStringLiteral("auto"));

        QImage image(64, 48, QImage::Format_RGB32);
        image.fill(Qt::yellow);

        QVERIFY(QMetaObject::invokeMethod(page.root(), "startScreenshotTranslation", Q_ARG(QVariant, image)));
        QTRY_VERIFY(page.text("Invalid API key"));
        QCOMPARE(ocrPtr->recognizeCalls, 0);
        QCOMPARE(server.receivedBodies.size(), 1);
        QCOMPARE(page.setting.visionModelStatus("LocalModel"), QStringLiteral("unknown"));
    }

    void autoModeNeverGuessesByModelName() {
        FakeChatServer server;
        QVERIFY(server.start());
        server.responses
            << ScriptedResponse{ 400, "Bad Request", "application/json",
                "{\"error\":{\"message\":\"deepseek-chat does not support image input\"}}", false }
            << answer("ocr fallback answer")
            << answer("second direct ocr answer");

        auto fakeOcr = std::make_unique<FakeOcrEngine>();
        fakeOcr->outputs << QStringLiteral("ocr source one") << QStringLiteral("ocr source two");
        FakeOcrEngine* ocrPtr = fakeOcr.get();

        Page page(std::move(fakeOcr));
        page.openTranslator(server, QStringLiteral("deepseek-chat"), QStringLiteral("auto"));

        QImage image(64, 48, QImage::Format_RGB32);
        image.fill(Qt::cyan);

        // Even for a name like "deepseek-chat", first run probes vision instead of
        // guessing from the model string, then falls back to OCR and remembers it.
        QVERIFY(QMetaObject::invokeMethod(page.root(), "startScreenshotTranslation", Q_ARG(QVariant, image)));
        QTRY_VERIFY(page.text("ocr fallback answer"));
        QCOMPARE(ocrPtr->recognizeCalls, 1);
        QCOMPARE(server.receivedBodies.size(), 2);
        QVERIFY(server.receivedBodies[0].contains("data:image/jpeg;base64,"));
        QVERIFY(!server.receivedBodies[1].contains("data:image/jpeg;base64,"));

        // Second run uses the remembered capability and goes straight to OCR.
        QVERIFY(QMetaObject::invokeMethod(page.root(), "startScreenshotTranslation", Q_ARG(QVariant, image)));
        QTRY_VERIFY(page.text("second direct ocr answer"));
        QCOMPARE(ocrPtr->recognizeCalls, 2);
        QCOMPARE(server.receivedBodies.size(), 3);
        QVERIFY(!server.receivedBodies[2].contains("data:image/jpeg;base64,"));
    }

    void previewRetryHonorsUpdatedScreenshotRoute() {
        FakeChatServer server;
        QVERIFY(server.start());
        server.responses << answer("vision first") << answer("ocr retry");

        auto fakeOcr = std::make_unique<FakeOcrEngine>();
        fakeOcr->outputs << QStringLiteral("ocr retry text");
        FakeOcrEngine* ocrPtr = fakeOcr.get();

        Page page(std::move(fakeOcr));
        page.openTranslator(server, QStringLiteral("VisionModel"), QStringLiteral("auto"));

        QImage image(64, 48, QImage::Format_RGB32);
        image.fill(Qt::magenta);
        QVERIFY(QMetaObject::invokeMethod(page.root(), "startScreenshotTranslation", Q_ARG(QVariant, image)));
        QTRY_VERIFY(page.text("vision first"));

        // Switch mode to OCR while preview is still visible; retrying must honor OCR.
        page.setting.screenshotTranslateMode(QStringLiteral("ocr"));
        page.click(qobject_cast<QQuickItem*>(qmlContext(page.root())->objectForName("transBtn")));
        QTRY_VERIFY(page.text("ocr retry"));
        QCOMPARE(ocrPtr->recognizeCalls, 1);
        QCOMPARE(server.receivedBodies.size(), 2);
        QVERIFY(!server.receivedBodies[1].contains("data:image/jpeg;base64,"));
    }

    void historyButtonSecondClickClosesPopup() {
        FakeChatServer server;
        Page page;
        page.openTranslator(server);
        auto* button = qobject_cast<QQuickItem*>(qmlContext(page.root())->objectForName("historyButton"));
        auto* popup = qmlContext(page.root())->objectForName("historyPopup");
        QVERIFY(button && popup);

        page.click(button);
        QTRY_VERIFY(popup->property("opened").toBool());

        // Clicking the toggle button while open closes via CloseOnPressOutside
        // on press; release must NOT immediately re-open the popup.
        page.click(button);
        QTRY_VERIFY(!popup->property("opened").toBool());
        QTest::qWait(80);
        QVERIFY(!popup->property("opened").toBool());
    }

    void languageComboPopupFitsInsideMinWindowHeight() {
        FakeChatServer server;
        Page page;
        page.view.resize(Setting::kMinWindowWidth, Setting::kMinWindowHeight);
        page.openTranslator(server);
        auto* combo = qobject_cast<QQuickItem*>(qmlContext(page.root())->objectForName("langSelector"));
        QVERIFY(combo);
        page.click(combo);
        auto* popup = combo->property("popup").value<QObject*>();
        QVERIFY(popup);
        QTRY_VERIFY(popup->property("opened").toBool());
        const qreal popupTop = combo->mapToScene(QPointF(0, popup->property("y").toReal())).y();
        const qreal popupBottom = popupTop + popup->property("height").toReal();
        QVERIFY2(popupBottom <= Setting::kMinWindowHeight,
                 qPrintable(QStringLiteral("popup bottom %1 exceeds min window height %2")
                                .arg(popupBottom).arg(Setting::kMinWindowHeight)));
    }
};

QTEST_MAIN(TestAppFlows)
#include "tst_appflows.moc"
