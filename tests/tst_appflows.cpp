#include <QCloseEvent>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QInputMethodEvent>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickView>
#include <QScreen>
#include <QStandardPaths>
#include <QUuid>
#include <QtTest>
#include <utility>

#include "ScriptedHttpServer.h"
#include "app/AutoStartManager.h"
#include "app/WindowDismissHelper.h"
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

// Keep the full-window test off the user's desktop, hotkeys and clipboard.
class FakeDesktop : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool hotkeysSupported READ supported CONSTANT)
    Q_PROPERTY(bool available READ supported CONSTANT)
    Q_PROPERTY(bool captureInProgress READ capturing CONSTANT)
public:
    bool supported() const { return true; }
    bool capturing() const { return false; }
    QString copied;
    QImage copiedImage;
    QImage clipboardImage;
    QMap<QString, QString> bindings;
    bool commandServerStopped = false;
    Q_INVOKABLE void stop() { commandServerStopped = true; }
    Q_INVOKABLE void setText(const QString& text) { copied = text; }
    Q_INVOKABLE QString text() const { return copied; }
    Q_INVOKABLE void setImage(const QImage& img) { copiedImage = img; }
    Q_INVOKABLE bool hasImage() const { return !clipboardImage.isNull(); }
    Q_INVOKABLE QImage image() const { return clipboardImage; }
    Q_INVOKABLE bool registerShortcut(const QString& action, const QString& chord) {
        bindings.insert(action, chord);
        return true;
    }
    Q_INVOKABLE void unregisterShortcut(const QString& action) { bindings.remove(action); }
    Q_INVOKABLE void requestSelectedText() { emit selectedTextFailed("No selected text found", false); }
    Q_INVOKABLE void cancelRequest() {}
    Q_INVOKABLE void captureInteractive() { emit imageCaptured(QImage(24, 24, QImage::Format_RGB32)); }
signals:
    void commandReceived(QString command);
    void leftButtonPressed();
    void shortcutActivated(QString actionId);
    void shortcutRegisterFailed(QString actionId, QString reason);
    void selectedTextReady(QString text);
    void selectedTextFailed(QString reason, bool permissionRequired);
    void imageCaptured(QImage image);
    void captureCanceled();
    void captureFailed(QString reason);
    void regionSelectionRequested();
};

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
    FakeDesktop clipboard;
    WindowDismissHelper windowDismiss;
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
        ctx->setContextProperty("windowDismiss", &windowDismiss);
        ctx->setContextProperty("globalClickMonitor", &clipboard);
        ctx->setContextProperty("appCommandServer", &clipboard);
        ctx->setContextProperty("initialCommand", QString());
        ctx->setContextProperty("startHidden", false);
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
        qmlRegisterType<FakeDesktop>("TransAI", 1, 0, "GlobalShortcutManager");
        qmlRegisterType<FakeDesktop>("TransAI", 1, 0, "SelectionTextProvider");
        qmlRegisterType<FakeDesktop>("TransAI", 1, 0, "ScreenshotCaptureService");
    }
    void cleanup() { QVERIFY(QDir(profile()).removeRecursively()); }

    void mainWindowRoutesCommandsAndRestoresTranslationSize() {
        Page page(std::make_unique<FakeOcrEngine>());
        page.setting.autoCheckUpdates(false);
        page.setting.displayLanguage("zh-CN");
        page.setting.updateConfig();
        QQmlComponent component(page.view.engine(), QUrl("qrc:/qml/main.qml"));
        QVERIFY2(component.isReady(), qPrintable(component.errorString()));
        std::unique_ptr<QObject> object(component.create());
        auto *window = qobject_cast<QQuickWindow*>(object.get());
        QVERIFY2(window, qPrintable(component.errorString()));
        QVERIFY(QTest::qWaitForWindowExposed(window));
        auto *ctx = qmlContext(window);
        auto *manager = qobject_cast<FakeDesktop*>(ctx->objectForName("shortcutManager"));
        QVERIFY(manager);
        QCOMPARE(manager->bindings.value("translate-selection"), "Alt+E");
        QCOMPARE(manager->bindings.value("translate-screenshot"), "Alt+D");
        QCOMPARE(manager->bindings.value("extract-text"), "Alt+F");
        const QSize compact = window->size();
        const auto area = window->screen()->availableGeometry();
        const QSize expanded(qMin(620, area.width()), qMin(760, int(area.height() * 0.9)));
        QCOMPARE(compact.height(), Setting::kMinWindowHeight);
        const QPoint pos = area.bottomRight() - QPoint(compact.width(), compact.height());
        window->setPosition(pos);

        // Settings opens as an independent window without morphing the translator.
        auto *settingsWin = qobject_cast<QQuickWindow*>(ctx->objectForName("settingsWindow"));
        QVERIFY(settingsWin);
        QVERIFY(!settingsWin->isVisible());
        QVERIFY(QMetaObject::invokeMethod(window, "openSettings"));
        QTRY_VERIFY(settingsWin->isVisible());
        QTRY_COMPARE(settingsWin->size(), expanded);
        QCOMPARE(window->size(), compact);
        QCOMPARE(window->position(), pos);

        emit manager->shortcutActivated("translate-selection");
        QTRY_COMPARE(window->size(), compact);
        auto *view = ctx->objectForName("appView");
        QVERIFY(view && view->property("visible").toBool());
        QVERIFY(view->property("inputText").toString().isEmpty());
        QVERIFY(!withText(window->contentItem(), "No selected text found"));
        QCOMPARE(page.setting.windowHeight(), 0);
        QCOMPARE(page.setting.settingsWindowHeight(), 0);
        QTRY_COMPARE(window->position(), pos);
        emit page.clipboard.commandReceived("extract-text");
        QTRY_COMPARE(page.clipboard.copied, "ocr text");
        QVERIFY(page.history.entries().isEmpty());

        // Resizing the standalone Settings window persists its own preferences
        // independently of the translator window.
        settingsWin->resize(572, 505);
        QTRY_COMPARE(page.setting.settingsWindowWidth(), 572);
        QTRY_COMPARE(page.setting.settingsWindowHeight(), 505);
        QVERIFY(QMetaObject::invokeMethod(settingsWin, "closeSettings"));
        QTRY_VERIFY(!settingsWin->isVisible());
        QCOMPARE(window->size(), compact);
        QCOMPARE(Setting().settingsWindowHeight(), 505);
        QCOMPARE(Setting().windowHeight(), 0);
        QVERIFY(QMetaObject::invokeMethod(window, "openSettings"));
        QTRY_VERIFY(settingsWin->isVisible());
        QTRY_COMPARE(settingsWin->size(), QSize(572, 505));
        QVERIFY(QMetaObject::invokeMethod(settingsWin, "closeSettings"));
    }

    void manualInputKeepsDraftAndEnterIsNotSubmit() {
        FakeChatServer server;
        QVERIFY(server.start());
        server.responses << answer("typed result");
        Page page;
        page.openTranslator(server);
        page.view.requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(&page.view));
        page.root()->setProperty("inputText", "draft");
        QVERIFY(QMetaObject::invokeMethod(page.root(), "showManualInput", Q_ARG(QVariant, "")));
        QTRY_VERIFY(page.root()->property("inputHasFocus").toBool());
        QCOMPARE(page.view.activeFocusItem()->property("selectedText").toString(), "draft");
        QTest::keyClick(&page.view, Qt::Key_A);
        QTest::keyClick(&page.view, Qt::Key_Return);
        QCOMPARE(page.root()->property("inputText").toString(), "a\n");
        QCOMPARE(server.receivedBodies.size(), 0);
        QTest::keyClick(&page.view, Qt::Key_Return, Qt::ControlModifier);
        QTRY_VERIFY(page.text("typed result"));
        QTest::keyClick(&page.view, Qt::Key_C, Qt::ControlModifier);
        QTRY_COMPARE(page.clipboard.copied, "typed result");
        QVERIFY(QMetaObject::invokeMethod(page.root(), "translateSelection", Q_ARG(QVariant, "  ")));
        QVERIFY(page.root()->property("inputText").toString().isEmpty());
        QVERIFY(!page.text("typed result"));
        QCOMPARE(server.receivedBodies.size(), 1);
    }

    void extractionCopiesOnceWithoutTranslationOrHistory() {
        FakeChatServer server;
        QVERIFY(server.start());
        server.responses << answer("translated later");
        auto engine = std::make_unique<FakeOcrEngine>();
        engine->outputs << "line one\nline two" << "   ";
        Page page(std::move(engine));
        page.openTranslator(server);
        page.history.addEntry("text", "line one\nline two", "must not appear", "English");
        QImage image(32, 32, QImage::Format_RGB32);
        QVERIFY(QMetaObject::invokeMethod(page.root(), "startTextExtraction", Q_ARG(QVariant, image)));
        QTRY_COMPARE(page.clipboard.copied, "line one\nline two");
        QVERIFY(page.text("Text extracted"));
        QVERIFY(!page.text("must not appear"));
        QVERIFY(page.root()->property("sourceOnly").toBool());
        QCOMPARE(page.history.entries().size(), 1);
        QCOMPARE(server.receivedBodies.size(), 0);
        page.root()->setProperty("inputText", "edited");
        QCOMPARE(page.clipboard.copied, "line one\nline two");
        QVERIFY(QMetaObject::invokeMethod(page.root(), "startTrans"));
        QTRY_VERIFY(page.text("translated later"));
        QCOMPARE(server.receivedBodies.size(), 1);
        QVERIFY(server.receivedBodies.first().contains("edited"));
        QVERIFY(!server.receivedBodies.first().contains("image_url"));
        QVERIFY(QMetaObject::invokeMethod(page.root(), "startTextExtraction", Q_ARG(QVariant, image)));
        QTRY_VERIFY(page.text("No text recognized in the screenshot"));
        QCOMPARE(page.clipboard.copied, "line one\nline two");
        QCOMPARE(page.history.entries().size(), 2);
    }

    void canceledExtractionCannotOverwriteClipboard() {
        Page page(std::make_unique<FakeOcrEngine>());
        page.setting.displayLanguage("en");
        page.open("AppView");
        page.clipboard.copied = "keep";
        QImage image(32, 32, QImage::Format_RGB32);
        QVERIFY(QMetaObject::invokeMethod(page.root(), "startTextExtraction", Q_ARG(QVariant, image)));
        QVERIFY(page.root()->property("statusBusy").toBool());
        QVERIFY(QMetaObject::invokeMethod(page.root(), "showManualInput", Q_ARG(QVariant, "")));
        emit page.ocr->recognized("late result");
        QVERIFY(!page.root()->property("statusBusy").toBool());
        QVERIFY(page.root()->property("inputText").toString().isEmpty());
        QCOMPARE(page.clipboard.copied, "keep");
        QVERIFY(page.history.entries().isEmpty());
    }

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
        QTest::addColumn<QSize>("captureSize");
        QTest::newRow("button") << false << QSize(1200, 360);
        QTest::newRow("shortcut-single-line") << true << QSize(540, 40);
        QTest::newRow("tiny") << false << QSize(16, 12);
    }

    void translateButtonResubmitsVisibleImage() {
        QFETCH(bool, keyboard);
        QFETCH(QSize, captureSize);
        FakeChatServer server;
        QVERIFY(server.start());
        server.responses << answer("first image") << answer("second image") << answer("draft translation");
        Page page;
        page.view.resize(Setting::kMinWindowWidth, Setting::kMinWindowHeight);
        page.openTranslator(server);
        const QString draft = "unsent private draft";
        page.root()->setProperty("inputText", draft);
        QImage image(captureSize, QImage::Format_RGB32);
        image.fill(Qt::red);
        QVERIFY(QMetaObject::invokeMethod(page.root(), "startScreenshotTranslation", Q_ARG(QVariant, image)));
        QTRY_VERIFY(page.text("first image"));
        QVERIFY(!page.text(draft));
        const auto item = [&](const QString& name) {
            return qobject_cast<QQuickItem*>(qmlContext(page.root())->objectForName(name));
        };
        auto* preview = item("screenshotPreviewImage");
        auto* input = item("inputItem");
        auto* header = item("header");
        auto* result = item("resultPanel");
        QVERIFY(preview && input && header && result);
        QVERIFY(preview->isVisible() && !input->isVisible());
        QCOMPARE(result->y(), header->height());
        QCOMPARE(page.root()->property("desiredWindowHeight").toInt(), Setting::kMinWindowHeight);
        QTRY_VERIFY(preview->width() > 0 && preview->height() > 0);
        const qreal dpr = page.view.devicePixelRatio();
        QVERIFY(preview->width() <= 50 && preview->width() * dpr <= captureSize.width());
        QVERIFY(preview->height() <= 18 && preview->height() * dpr <= captureSize.height());
        QVERIFY(header->boundingRect().contains(preview->mapRectToItem(header, preview->boundingRect())));
        // Software grabWindow() can return physical pixels tagged as DPR 1.
        const QPoint center = (preview->mapToScene(preview->boundingRect().center()) * dpr).toPoint();
        QTRY_VERIFY([&] {
            const QImage frame = page.view.grabWindow();
            return !frame.isNull() && frame.pixelColor(center).red() > 240 && frame.pixelColor(center).green() < 20;
        }());
        if (keyboard) {
            page.view.requestActivate();
            QVERIFY(QTest::qWaitForWindowActive(&page.view));
            QTest::keyClick(&page.view, Qt::Key_Return, Qt::ControlModifier);
        } else {
            page.click(qobject_cast<QQuickItem*>(qmlContext(page.root())->objectForName("transBtn")));
        }
        QTRY_VERIFY(page.text("second image"));
        QCOMPARE(server.receivedBodies.size(), 2);
        const auto messages = QJsonDocument::fromJson(server.receivedBodies[1]).object().value("messages").toArray();
        const auto content = messages.last().toObject().value("content").toArray();
        const auto dataUrl = content.last().toObject().value("image_url").toObject().value("url").toString();
        QVERIFY(dataUrl.startsWith("data:image/jpeg;base64,"));
        QCOMPARE(QImage::fromData(QByteArray::fromBase64(dataUrl.section(',', 1).toLatin1())).size(), captureSize);
        QCOMPARE(server.receivedBodies[1], server.receivedBodies[0]);
        QVERIFY(!server.receivedBodies[1].contains(draft.toUtf8()));
        auto* dismissBtn = item("dismissScreenshotBtn");
        QVERIFY(dismissBtn && dismissBtn->isVisible());
        page.click(dismissBtn);
        QTRY_VERIFY(page.text(draft));
        QVERIFY(input->isVisible() && !preview->isVisible());
        QCOMPARE(result->y(), input->y() + input->height());
        page.click(qobject_cast<QQuickItem*>(qmlContext(page.root())->objectForName("transBtn")));
        QTRY_VERIFY(page.text("draft translation"));
        QVERIFY(server.receivedBodies.last().contains(draft.toUtf8()));
    }

    void floatingPreviewWindowOpensHighResPinsAndDismisses() {
        FakeChatServer server;
        QVERIFY(server.start());
        server.responses << answer("translated screenshot");
        Page page;
        page.view.resize(480, Setting::kMinWindowHeight);
        page.openTranslator(server);
        const QString draft = "draft before screenshot";
        page.root()->setProperty("inputText", draft);

        QImage image(1280, 720, QImage::Format_RGB32);
        image.fill(Qt::darkBlue);
        QVERIFY(QMetaObject::invokeMethod(page.root(), "startScreenshotTranslation", Q_ARG(QVariant, image)));
        QTRY_VERIFY(page.text("translated screenshot"));

        // Store keeps full high-res display dimensions instead of crushing to 200x72.
        QCOMPARE(page.images.imageSize(), QSize(1280, 720));

        auto* ctx = qmlContext(page.root());
        auto* previewBtn = qobject_cast<QQuickItem*>(ctx->objectForName("screenshotPreviewBtn"));
        auto* dismissBtn = qobject_cast<QQuickItem*>(ctx->objectForName("dismissScreenshotBtn"));
        auto* previewWindow = qobject_cast<QQuickWindow*>(ctx->objectForName("screenshotPreviewWindow"));
        QVERIFY(previewBtn && dismissBtn && previewWindow);
        QVERIFY(!previewWindow->isVisible());

        // Clicking the thumbnail opens and pins the independent floating preview
        // window at a genuinely large readable size exceeding the compact host height.
        page.click(previewBtn);
        QTRY_VERIFY(previewWindow->isVisible());
        QVERIFY(page.root()->property("previewPinned").toBool());
        QVERIFY2(previewWindow->width() >= 320 && previewWindow->height() > Setting::kMinWindowHeight,
                 qPrintable(QStringLiteral("preview window too small: %1x%2")
                                .arg(previewWindow->width()).arg(previewWindow->height())));

        // Clicking the thumbnail a second time toggles the pinned preview closed.
        page.click(previewBtn);
        QTRY_VERIFY(!previewWindow->isVisible());
        QVERIFY(!page.root()->property("previewPinned").toBool());
        QVERIFY(page.root()->property("hasPreview").toBool());

        // Re-opening and dismissing popups (Esc path) closes only the preview window.
        page.click(previewBtn);
        QTRY_VERIFY(previewWindow->isVisible());
        QVariant dismissed;
        QVERIFY(QMetaObject::invokeMethod(page.root(), "dismissPopups", Q_RETURN_ARG(QVariant, dismissed)));
        QCOMPARE(dismissed.toBool(), true);
        QTRY_VERIFY(!previewWindow->isVisible());
        QVERIFY(page.root()->property("hasPreview").toBool());

        // Re-opening and clicking the split close button closes the preview and
        // restores the preserved text draft.
        page.click(previewBtn);
        QTRY_VERIFY(previewWindow->isVisible());
        page.click(dismissBtn);
        QTRY_VERIFY(!previewWindow->isVisible());
        QVERIFY(!page.root()->property("hasPreview").toBool());
        QTRY_VERIFY(page.text(draft));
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
        // Two-step confirmation prevents accidental one-click wipes.
        QTRY_VERIFY(page.text("Confirm clear?"));
        QVERIFY(page.text("sensitive source"));
        page.click(page.text("Confirm clear?"));
        QTRY_VERIFY(page.text("Could not clear history. Check disk space and file permissions."));
        QVERIFY(page.text("sensitive source"));
        QVERIFY(QDir().rmdir(path));
        QVERIFY(QFile::rename(backup, path));
        page.click(page.text("Clear"));
        QTRY_VERIFY(page.text("Confirm clear?"));
        page.click(page.text("Confirm clear?"));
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

    void toolbarLightingReachesBothEdgesAfterResize() {
        Page page;
        page.open("AppView");
        // A 760px centered canvas used to leave a 12px unlit strip on each
        // side at this width. Sample the toolbar away from icons and corners.
        page.view.resize(784, 220);
        QTRY_COMPARE(page.root()->width(), 784);
        QTRY_VERIFY([&] {
            const QImage frame = page.view.grabWindow();
            if (frame.isNull()) return false;
            const auto color = [&](int x) {
                return frame.pixelColor(QPoint(x, 16) * page.view.devicePixelRatio());
            };
            for (int edge : {12, 772}) {
                const auto a = color(edge - 2);
                const auto b = color(edge + 2);
                if (qAbs(a.red() - b.red()) > 4 || qAbs(a.green() - b.green()) > 4
                    || qAbs(a.blue() - b.blue()) > 4) return false;
            }
            return true;
        }());
    }

    void resultSurfaceStartsCompactAndGrowsWithContent() {
        FakeChatServer server;
        Page page;
        page.openTranslator(server);
        QTRY_COMPARE(page.root()->property("desiredWindowHeight").toInt(), Setting::kMinWindowHeight);

        page.history.addEntry("text", "hello", "Hello", "English");
        QVERIFY(QMetaObject::invokeMethod(page.root(), "translateSelection", Q_ARG(QVariant, QStringLiteral("hello"))));
        QTRY_COMPARE(page.root()->property("desiredWindowHeight").toInt(), Setting::kMinWindowHeight);

        QString longResult;
        for (int i = 0; i < 30; ++i) {
            longResult += QStringLiteral("Long translation line %1.\n").arg(i);
        }
        page.history.addEntry("text", "long", longResult, "English");
        QVERIFY(QMetaObject::invokeMethod(page.root(), "translateSelection", Q_ARG(QVariant, QStringLiteral("long"))));
        QTRY_VERIFY(page.root()->property("desiredWindowHeight").toInt() > Setting::kMinWindowHeight);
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

    void switchingTargetLanguageAutoRetranslatesAndAutoHandlesKana() {
        FakeChatServer server;
        QVERIFY(server.start());
        server.responses << answer("first english") << answer("second japanese");
        Page page;
        page.openTranslator(server);
        QVERIFY(QMetaObject::invokeMethod(page.root(), "translateSelection", Q_ARG(QVariant, QStringLiteral("你好"))));
        QTRY_VERIFY(page.text("first english"));
        QCOMPARE(server.receivedBodies.size(), 1);

        auto* combo = qobject_cast<QQuickItem*>(qmlContext(page.root())->objectForName("langSelector"));
        QVERIFY(combo);
        combo->setProperty("currentIndex", 4); // 日本語
        QMetaObject::invokeMethod(combo, "activated", Q_ARG(int, 4));
        QTRY_VERIFY(page.text("second japanese"));
        QCOMPARE(server.receivedBodies.size(), 2);
        QVERIFY(server.receivedBodies.last().contains("日本語"));

        // Auto target language for Japanese Kana follows the UI language.
        combo->setProperty("currentIndex", 0); // Auto
        page.setting.displayLanguage("zh-CN");
        QVariant target;
        QVERIFY(QMetaObject::invokeMethod(page.root(), "targetLanguage",
                                          Q_RETURN_ARG(QVariant, target),
                                          Q_ARG(QVariant, QStringLiteral("こんにちは"))));
        QCOMPARE(target.toString(), QStringLiteral("简体中文"));

        page.setting.displayLanguage("en");
        QVERIFY(QMetaObject::invokeMethod(page.root(), "targetLanguage",
                                          Q_RETURN_ARG(QVariant, target),
                                          Q_ARG(QVariant, QStringLiteral("こんにちは"))));
        QCOMPARE(target.toString(), QStringLiteral("English"));

        // Mixed English technical text with an occasional Chinese word stays
        // English -> Simplified Chinese instead of misclassifying as Chinese.
        QVERIFY(QMetaObject::invokeMethod(page.root(), "targetLanguage",
                                          Q_RETURN_ARG(QVariant, target),
                                          Q_ARG(QVariant, QStringLiteral("Call the 函数 render() to update layout"))));
        QCOMPARE(target.toString(), QStringLiteral("简体中文"));

        // Predominantly Chinese text with an embedded English identifier -> English.
        QVERIFY(QMetaObject::invokeMethod(page.root(), "targetLanguage",
                                          Q_RETURN_ARG(QVariant, target),
                                          Q_ARG(QVariant, QStringLiteral("调用 render 函数更新界面布局"))));
        QCOMPARE(target.toString(), QStringLiteral("English"));
    }

    void clipboardImagePasteTriggersScreenshotTranslation() {
        FakeChatServer server;
        QVERIFY(server.start());
        server.responses << answer("pasted image result");
        Page page;
        page.openTranslator(server);
        page.view.requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(&page.view));

        QImage img(40, 30, QImage::Format_RGB32);
        img.fill(Qt::darkGreen);
        page.clipboard.clipboardImage = img;

        QTest::keyClick(&page.view, Qt::Key_V, Qt::ControlModifier);
        QTRY_VERIFY(page.text("pasted image result"));
        QCOMPARE(server.receivedBodies.size(), 1);
        QVERIFY(server.receivedBodies.first().contains("data:image/jpeg;base64,"));
    }

    void errorShowsRecoveryActionsAndEscapeLeavesSettingsBeforeHiding() {
        Page page(std::make_unique<FakeOcrEngine>());
        page.setting.autoCheckUpdates(false);
        page.setting.applyProviderConfig("openai");
        page.setting.openaiApiKey("");
        page.setting.displayLanguage("en");
        page.setting.updateConfig();
        QQmlComponent component(page.view.engine(), QUrl("qrc:/qml/main.qml"));
        QVERIFY2(component.isReady(), qPrintable(component.errorString()));
        std::unique_ptr<QObject> object(component.create());
        auto* window = qobject_cast<QQuickWindow*>(object.get());
        QVERIFY2(window, qPrintable(component.errorString()));
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));

        auto* ctx = qmlContext(window);
        auto* appView = qobject_cast<QQuickItem*>(ctx->objectForName("appView"));
        QVERIFY(appView);
        QVERIFY(QMetaObject::invokeMethod(appView, "translateSelection", Q_ARG(QVariant, QStringLiteral("hello"))));
        QTRY_VERIFY(withText(window->contentItem(), "Open Settings"));
        QTRY_VERIFY(withText(window->contentItem(), "Retry"));

        // Open standalone Settings window, then press Escape inside it:
        // closes only Settings without hiding the translator window.
        QVERIFY(QMetaObject::invokeMethod(window, "openSettings"));
        auto* settingsWin = qobject_cast<QQuickWindow*>(ctx->objectForName("settingsWindow"));
        QVERIFY(settingsWin);
        QTRY_VERIFY(settingsWin->isVisible());
        settingsWin->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(settingsWin));
        QTest::keyClick(settingsWin, Qt::Key_Escape);
        QTRY_VERIFY(!settingsWin->isVisible());
        QVERIFY(window->isVisible());
    }

    void updateRestartQuitsEvenAfterOpeningSettingsWindow() {
        Page page(std::make_unique<FakeOcrEngine>());
        page.setting.autoCheckUpdates(false);
        page.setting.displayLanguage("en");
        page.setting.updateConfig();
        QQmlComponent component(page.view.engine(), QUrl("qrc:/qml/main.qml"));
        QVERIFY2(component.isReady(), qPrintable(component.errorString()));
        std::unique_ptr<QObject> object(component.create());
        auto* window = qobject_cast<QQuickWindow*>(object.get());
        QVERIFY2(window, qPrintable(component.errorString()));
        QVERIFY(QTest::qWaitForWindowExposed(window));

        auto* ctx = qmlContext(window);
        auto* settingsWin = qobject_cast<QQuickWindow*>(ctx->objectForName("settingsWindow"));
        QVERIFY(settingsWin);

        // Open Settings so its native window handle is realized, then verify
        // a normal close hides Settings instead of closing/exiting.
        QVERIFY(QMetaObject::invokeMethod(window, "openSettings"));
        QTRY_VERIFY(settingsWin->isVisible());
        {
            QCloseEvent normalClose;
            QCoreApplication::sendEvent(settingsWin, &normalClose);
            QVERIFY(!normalClose.isAccepted());
            QTRY_VERIFY(!settingsWin->isVisible());
        }

        // Trigger the self-update restart signal: it must release the single-instance
        // server, hide the tray icon, allow SettingsWindow to accept QCloseEvent
        // (so Qt.quit() is not vetoed by tryCloseAllWindows()), and emit QQmlEngine::quit().
        QSignalSpy quitSpy(page.view.engine(), &QQmlEngine::quit);
        emit page.updateService.readyToRestartForUpdate();
        QTRY_COMPARE(quitSpy.count(), 1);
        QVERIFY(page.clipboard.commandServerStopped);
        QCOMPARE(window->property("trayVisible").toBool(), false);
        {
            QCloseEvent quitClose;
            QCoreApplication::sendEvent(settingsWin, &quitClose);
            QVERIFY(quitClose.isAccepted());
        }
    }

    void trayQuitExitsCleanlyEvenAfterOpeningSettingsWindow() {
        Page page(std::make_unique<FakeOcrEngine>());
        page.setting.autoCheckUpdates(false);
        page.setting.displayLanguage("en");
        page.setting.updateConfig();
        QQmlComponent component(page.view.engine(), QUrl("qrc:/qml/main.qml"));
        QVERIFY2(component.isReady(), qPrintable(component.errorString()));
        std::unique_ptr<QObject> object(component.create());
        auto* window = qobject_cast<QQuickWindow*>(object.get());
        QVERIFY2(window, qPrintable(component.errorString()));
        QVERIFY(QTest::qWaitForWindowExposed(window));

        auto* ctx = qmlContext(window);
        auto* settingsWin = qobject_cast<QQuickWindow*>(ctx->objectForName("settingsWindow"));
        QVERIFY(settingsWin);

        QVERIFY(QMetaObject::invokeMethod(window, "openSettings"));
        QTRY_VERIFY(settingsWin->isVisible());

        // Simulate clicking Quit in the system tray while Settings is open.
        QSignalSpy quitSpy(page.view.engine(), &QQmlEngine::quit);
        QVERIFY(QMetaObject::invokeMethod(window, "quitApplication"));
        QTRY_COMPARE(quitSpy.count(), 1);
        QVERIFY(page.clipboard.commandServerStopped);
        QCOMPARE(window->property("trayVisible").toBool(), false);
        QTRY_VERIFY(!settingsWin->isVisible());
        QTRY_VERIFY(!window->isVisible());
        {
            QCloseEvent quitClose;
            QCoreApplication::sendEvent(settingsWin, &quitClose);
            QVERIFY(quitClose.isAccepted());
        }
    }

    void screenshotAdvancedCollapseRestoresExactCardHeight() {
        Page page;
        page.setting.displayLanguage("en");
        page.setting.updateConfig();
        page.open("SettingView");
        QVERIFY(QMetaObject::invokeMethod(page.root(), "reload"));
        QCoreApplication::processEvents();

        auto* section = qobject_cast<QQuickItem*>(qmlContext(page.root())->objectForName("screenshotSection"));
        QVERIFY(section);
        QTest::qWait(50);
        const qreal collapsedHeight = section->height();
        QVERIFY(collapsedHeight > 0);

        section->setProperty("advancedExpanded", true);
        QTRY_VERIFY(section->height() > collapsedHeight + 40);

        section->setProperty("advancedExpanded", false);
        QTRY_COMPARE(section->height(), collapsedHeight);
    }

    void autoVisionScreenshotUsesBilingualAutoPrompt() {
        FakeChatServer server;
        QVERIFY(server.start());
        server.responses << answer("auto vision result");
        Page page;
        page.setting.applyProviderConfig("ollama");
        page.setting.ollamaModel("test-vision");
        page.setting.ollamaApiServer(url(server));
        page.setting.screenshotTranslateMode("vision");
        page.setting.targetLanguage("__auto__");
        page.setting.displayLanguage("zh-CN");
        page.open("AppView");

        QImage image(64, 48, QImage::Format_RGB32);
        image.fill(Qt::darkCyan);
        QVERIFY(QMetaObject::invokeMethod(page.root(), "startScreenshotTranslation", Q_ARG(QVariant, image)));
        QTRY_VERIFY(page.text("auto vision result"));
        QCOMPARE(server.receivedBodies.size(), 1);
        QVERIFY(server.receivedBodies.first().contains("predominantly Chinese"));
    }

    void modelDiscoveryPreservesListOnFailureForSameServer() {
        FakeChatServer serverA;
        FakeChatServer serverB;
        QVERIFY(serverA.start());
        QVERIFY(serverB.start());
        const QJsonDocument okBody(QJsonObject{{"models", QJsonArray{QJsonObject{{"name", "qwen2.5"}}}}});
        serverA.responses << ScriptedResponse{200, "OK", "application/json", okBody.toJson(QJsonDocument::Compact)};
        serverA.responses << ScriptedResponse{500, "Internal Server Error", "application/json", R"({"error":{"message":"boom"}})"};
        serverB.responses << ScriptedResponse{500, "Internal Server Error", "application/json", R"({"error":{"message":"other boom"}})"};

        ModelDiscoveryService discovery;
        discovery.detectModels(url(serverA), QString(), QStringLiteral("ollama"));
        QTRY_COMPARE(discovery.availableModels(), QStringList{QStringLiteral("qwen2.5")});
        QVERIFY(!discovery.lastDetectedTime().isEmpty());
        QVERIFY(!discovery.lastDetectFailed());

        // Same provider/server refresh failure preserves the previous list, and
        // error/lastDetectFailed are already populated when isDetectingChanged(false) fires.
        QString errorAtDetectFinish;
        bool failedAtDetectFinish = false;
        QObject::connect(&discovery, &ModelDiscoveryService::isDetectingChanged, &discovery, [&]() {
            if (!discovery.isDetecting()) {
                errorAtDetectFinish = discovery.error();
                failedAtDetectFinish = discovery.lastDetectFailed();
            }
        });
        discovery.detectModels(url(serverA), QString(), QStringLiteral("ollama"));
        QTRY_VERIFY(!discovery.isDetecting() && discovery.lastDetectFailed());
        QCOMPARE(errorAtDetectFinish, QStringLiteral("boom"));
        QVERIFY(failedAtDetectFinish);
        QCOMPARE(discovery.availableModels(), QStringList{QStringLiteral("qwen2.5")});
        QCOMPARE(discovery.error(), QStringLiteral("boom"));

        // Switching endpoint clears the old list so models do not leak across servers.
        discovery.detectModels(url(serverB), QString(), QStringLiteral("ollama"));
        QTRY_VERIFY(discovery.lastDetectFailed());
        QVERIFY(discovery.availableModels().isEmpty());
        QVERIFY(discovery.lastDetectedTime().isEmpty());
    }

    void switchingProviderBypassesHistoryCache() {
        FakeChatServer server;
        QVERIFY(server.start());
        server.responses << answer("fresh ollama answer");
        Page page;
        page.history.clear();
        page.history.addEntry("text", "hello", "stale openai answer", "English", "openai", "gpt-4o-mini");
        page.setting.applyProviderConfig("openai");
        page.setting.openaiApiServer(url(server));
        page.setting.openaiApiKey("sk-test-1234567890");
        page.setting.ollamaApiServer(url(server));
        page.setting.ollamaModel("qwen2.5");
        page.setting.targetLanguage("English");
        page.setting.displayLanguage("en");
        page.open("AppView");

        QVERIFY(QMetaObject::invokeMethod(page.root(), "translateSelection", Q_ARG(QVariant, QStringLiteral("hello"))));
        QTRY_VERIFY(page.text("stale openai answer"));
        QCOMPARE(server.receivedBodies.size(), 0);

        // Switching provider bypasses cache even though the same source+lang exists in history.
        QVERIFY(QMetaObject::invokeMethod(page.root(), "switchProvider", Q_ARG(QVariant, QStringLiteral("ollama"))));
        QTRY_VERIFY(page.text("fresh ollama answer"));
        QCOMPARE(server.receivedBodies.size(), 1);
    }

    void ocrAutoCopySwitchControlsClipboardAndSync() {
        auto ocr = std::make_unique<FakeOcrEngine>();
        ocr->outputs << QStringLiteral("first ocr") << QStringLiteral("second ocr");
        Page page(std::move(ocr));
        page.setting.displayLanguage("en");
        page.setting.ocrAutoCopy(true);
        page.open("AppView");

        QImage image(64, 48, QImage::Format_RGB32);
        image.fill(Qt::white);
        QVERIFY(QMetaObject::invokeMethod(page.root(), "startTextExtraction", Q_ARG(QVariant, image)));
        QTRY_COMPARE(page.clipboard.copied, QStringLiteral("first ocr"));

        // Editing syncs to clipboard when clipboard still matches last auto-copied value.
        page.root()->setProperty("inputText", QStringLiteral("edited ocr"));
        QTRY_COMPARE(page.clipboard.copied, QStringLiteral("edited ocr"));

        // If the user copies something externally, subsequent OCR edits do not overwrite it.
        page.clipboard.copied = QStringLiteral("external user copy");
        page.root()->setProperty("inputText", QStringLiteral("edited again"));
        QTest::qWait(550);
        QCOMPARE(page.clipboard.copied, QStringLiteral("external user copy"));
        QVERIFY(page.root()->property("ocrClipboardDirty").toBool());

        // When disabled in Settings, OCR extraction does not touch the clipboard.
        page.setting.ocrAutoCopy(false);
        page.clipboard.copied = QStringLiteral("untouched");
        QVERIFY(QMetaObject::invokeMethod(page.root(), "startTextExtraction", Q_ARG(QVariant, image)));
        QTRY_COMPARE(page.root()->property("inputText").toString(), QStringLiteral("second ocr"));
        QTest::qWait(550);
        QCOMPARE(page.clipboard.copied, QStringLiteral("untouched"));
    }

    void screenshotCancelRestoresWindowOnlyIfPreviouslyVisible() {
        Page page(std::make_unique<FakeOcrEngine>());
        page.setting.autoCheckUpdates(false);
        page.setting.displayLanguage("en");
        page.setting.updateConfig();
        QQmlComponent component(page.view.engine(), QUrl("qrc:/qml/main.qml"));
        QVERIFY2(component.isReady(), qPrintable(component.errorString()));
        std::unique_ptr<QObject> object(component.create());
        auto* window = qobject_cast<QQuickWindow*>(object.get());
        QVERIFY2(window, qPrintable(component.errorString()));
        QVERIFY(QTest::qWaitForWindowExposed(window));

        auto* ctx = qmlContext(window);
        auto* screenshotCapture = ctx->objectForName("screenshotCapture");
        QVERIFY(screenshotCapture);

        // Started while visible -> cancel restores visibility at original position.
        QVERIFY(window->isVisible());
        const QPoint originalPos = window->position();
        QVERIFY(QMetaObject::invokeMethod(window, "handleApplicationCommand", Q_ARG(QVariant, QStringLiteral("translate-screenshot"))));
        QTRY_VERIFY(!window->isVisible());
        QMetaObject::invokeMethod(screenshotCapture, "captureCanceled");
        QTRY_VERIFY(window->isVisible());
        QCOMPARE(window->position(), originalPos);

        // Started while hidden -> cancel keeps it hidden (avoid firing real OS capture
        // which would immediately complete and show the window in tests).
        window->hide();
        QTRY_VERIFY(!window->isVisible());
        window->setProperty("captureCommand", QStringLiteral("translate-screenshot"));
        window->setProperty("restoreWindowOnCaptureCancel", false);
        QMetaObject::invokeMethod(screenshotCapture, "captureCanceled");
        QTest::qWait(150);
        QVERIFY(!window->isVisible());
        QCOMPARE(window->property("captureCommand").toString(), QString());
    }

    void staleWindowHeightDoesNotLockTranslatorOpen() {
        Page page(std::make_unique<FakeOcrEngine>());
        page.setting.autoCheckUpdates(false);
        page.setting.displayLanguage("en");
        page.setting.windowWidth(780);
        page.setting.windowHeight(675);
        page.setting.updateConfig();
        QQmlComponent component(page.view.engine(), QUrl("qrc:/qml/main.qml"));
        QVERIFY2(component.isReady(), qPrintable(component.errorString()));
        std::unique_ptr<QObject> object(component.create());
        auto* window = qobject_cast<QQuickWindow*>(object.get());
        QVERIFY2(window, qPrintable(component.errorString()));
        QVERIFY(QTest::qWaitForWindowExposed(window));

        // Width preference is honored, while stale height does not produce a tall blank window.
        QTRY_COMPARE(window->width(), 780);
        QTRY_VERIFY(window->height() < 300);

        // Even after a manual height override within a session, a new session refits to content.
        auto* ctx = qmlContext(window);
        auto* sizing = ctx->objectForName("sizing");
        QVERIFY(sizing);
        sizing->setProperty("manualHeight", true);
        QVERIFY(QMetaObject::invokeMethod(sizing, "beginSession"));
        QCOMPARE(sizing->property("manualHeight").toBool(), false);
    }

    void settingsWindowHasNoTransientParent() {
        Page page(std::make_unique<FakeOcrEngine>());
        page.setting.autoCheckUpdates(false);
        page.setting.displayLanguage("en");
        page.setting.updateConfig();
        QQmlComponent component(page.view.engine(), QUrl("qrc:/qml/main.qml"));
        QVERIFY2(component.isReady(), qPrintable(component.errorString()));
        std::unique_ptr<QObject> object(component.create());
        auto* window = qobject_cast<QQuickWindow*>(object.get());
        QVERIFY2(window, qPrintable(component.errorString()));
        QVERIFY(QTest::qWaitForWindowExposed(window));

        auto* settingsWin = qobject_cast<QQuickWindow*>(qmlContext(window)->objectForName("settingsWindow"));
        QVERIFY(settingsWin);
        QVERIFY(QMetaObject::invokeMethod(window, "openSettings"));
        QTRY_VERIFY(settingsWin->isVisible());
        QCOMPARE(settingsWin->transientParent(), nullptr);
    }

    void reverseTranslatePreservesPersistedTargetLanguage() {
        FakeChatServer server;
        QVERIFY(server.start());
        server.responses << answer("Hello world") << answer("你好世界") << answer("Goodbye");
        Page page;
        page.openTranslator(server);
        page.setting.targetLanguage("English");
        page.setting.updateConfig();

        QVERIFY(QMetaObject::invokeMethod(page.root(), "translateSelection", Q_ARG(QVariant, QStringLiteral("你好世界"))));
        QTRY_VERIFY(page.text("Hello world"));
        QCOMPARE(server.receivedBodies.size(), 1);
        QVERIFY(server.receivedBodies.last().contains("English"));

        // Reverse translate uses temporary target without overwriting setting.targetLanguage.
        QVERIFY(QMetaObject::invokeMethod(page.root(), "reverseTranslate"));
        QTRY_VERIFY(page.text("你好世界"));
        QCOMPARE(server.receivedBodies.size(), 2);
        QVERIFY(server.receivedBodies.last().contains("简体中文"));
        QCOMPARE(page.setting.targetLanguage(), QStringLiteral("English"));
        QCOMPARE(Setting().targetLanguage(), QStringLiteral("English"));

        // Next fresh selection restores the user's preferred target language.
        QVERIFY(QMetaObject::invokeMethod(page.root(), "translateSelection", Q_ARG(QVariant, QStringLiteral("再见"))));
        QTRY_VERIFY(page.text("Goodbye"));
        QCOMPARE(server.receivedBodies.size(), 3);
        QVERIFY(server.receivedBodies.last().contains("English"));
    }

    void manualLongInputAutoCollapsesOnceWithoutFightingManualExpand() {
        FakeChatServer server;
        QVERIFY(server.start());
        server.responses << answer("first long result") << answer("second long result");
        Page page;
        page.openTranslator(server);

        const QString longText = QStringLiteral("Line one.\nLine two.\nLine three.\nLine four.\nLine five.");
        page.root()->setProperty("inputText", longText);
        QVERIFY(QMetaObject::invokeMethod(page.root(), "startTrans"));
        QTRY_VERIFY(page.text("first long result"));
        QCOMPARE(page.root()->property("inputCollapsed").toBool(), true);

        // User expands the source to inspect it; retranslating the same text keeps it expanded.
        page.root()->setProperty("inputCollapsed", false);
        QVERIFY(QMetaObject::invokeMethod(page.root(), "submitTranslation", Q_ARG(QVariant, true)));
        QTRY_VERIFY(page.text("second long result"));
        QCOMPARE(page.root()->property("inputCollapsed").toBool(), false);
    }

    void enginePillStaysVisibleAcrossCachedAndIncompleteStates() {
        FakeChatServer server;
        QVERIFY(server.start());
        server.responses << answer("partial text", "length");
        Page page(std::make_unique<FakeOcrEngine>());
        page.openTranslator(server, QStringLiteral("test-model"));
        page.history.addEntry("text", "cached-src", "cached-dst", "English", "ollama", "test-model");

        auto* enginePill = qobject_cast<QQuickItem*>(qmlContext(page.root())->objectForName("enginePill"));
        QVERIFY(enginePill);

        // Cached state: both enginePill and "From history" status are visible.
        QVERIFY(QMetaObject::invokeMethod(page.root(), "translateSelection", Q_ARG(QVariant, QStringLiteral("cached-src"))));
        QTRY_VERIFY(page.text("From history"));
        QVERIFY(enginePill->isVisible());

        // Incomplete state: enginePill stays visible alongside "Incomplete".
        QVERIFY(QMetaObject::invokeMethod(page.root(), "translateSelection", Q_ARG(QVariant, QStringLiteral("uncached"))));
        QTRY_VERIFY(page.text("Incomplete"));
        QVERIFY(enginePill->isVisible());

        // Local OCR extraction hides enginePill since no AI engine is used.
        QImage img(32, 32, QImage::Format_RGB32);
        QVERIFY(QMetaObject::invokeMethod(page.root(), "startTextExtraction", Q_ARG(QVariant, img)));
        QTRY_VERIFY(page.text("Text extracted"));
        QVERIFY(!enginePill->isVisible());
    }

    void copyAndCloseShortcutCopiesAndHidesMainWindow() {
        FakeChatServer server;
        QVERIFY(server.start());
        server.responses << answer("copied and closed");
        Page page(std::make_unique<FakeOcrEngine>());
        page.setting.autoCheckUpdates(false);
        page.setting.applyProviderConfig("ollama");
        page.setting.ollamaModel("test-model");
        page.setting.ollamaApiServer(url(server));
        page.setting.targetLanguage("English");
        page.setting.displayLanguage("en");
        page.setting.updateConfig();

        QQmlComponent component(page.view.engine(), QUrl("qrc:/qml/main.qml"));
        QVERIFY2(component.isReady(), qPrintable(component.errorString()));
        std::unique_ptr<QObject> object(component.create());
        auto* window = qobject_cast<QQuickWindow*>(object.get());
        QVERIFY2(window, qPrintable(component.errorString()));
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));

        auto* appView = qobject_cast<QQuickItem*>(qmlContext(window)->objectForName("appView"));
        QVERIFY(appView);
        QVERIFY(QMetaObject::invokeMethod(appView, "translateSelection", Q_ARG(QVariant, QStringLiteral("hello"))));
        QTRY_VERIFY(withText(window->contentItem(), "copied and closed"));

        QTest::keyClick(window, Qt::Key_C, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_COMPARE(page.clipboard.copied, QStringLiteral("copied and closed"));
        QTRY_VERIFY(!window->isVisible());
    }

    void hiddenWindowSnapsToCompactHeightBeforeNewSessionShows() {
        FakeChatServer server;
        QVERIFY(server.start());
        server.responses << ScriptedResponse{200, "OK", "text/event-stream", {}, true};
        Page page(std::make_unique<FakeOcrEngine>());
        page.setting.autoCheckUpdates(false);
        page.setting.applyProviderConfig("ollama");
        page.setting.ollamaModel("test-model");
        page.setting.ollamaApiServer(url(server));
        page.setting.targetLanguage("English");
        page.setting.displayLanguage("en");
        page.setting.updateConfig();

        QQmlComponent component(page.view.engine(), QUrl("qrc:/qml/main.qml"));
        QVERIFY2(component.isReady(), qPrintable(component.errorString()));
        std::unique_ptr<QObject> object(component.create());
        auto* window = qobject_cast<QQuickWindow*>(object.get());
        QVERIFY2(window, qPrintable(component.errorString()));
        QVERIFY(QTest::qWaitForWindowExposed(window));

        window->resize(Setting::kDefaultWindowWidth, 520);
        QTRY_COMPARE(window->height(), 520);
        window->hide();
        QTRY_VERIFY(!window->isVisible());

        auto* appView = qobject_cast<QQuickItem*>(qmlContext(window)->objectForName("appView"));
        QVERIFY(appView);
        QVERIFY(QMetaObject::invokeMethod(appView, "translateSelection", Q_ARG(QVariant, QStringLiteral("hi"))));
        // Snapped synchronously while still hidden, before showMainWindow() runs.
        QVERIFY2(window->height() < 300,
                 qPrintable(QStringLiteral("Expected compact height while hidden, got %1").arg(window->height())));
        server.finishPending(answer("Hi"));
    }

    void historyPopupSupportsDirectBackspaceDeleteCtrlCCopyAndModelSearch() {
        FakeChatServer server;
        Page page;
        page.openTranslator(server);
        page.history.addEntry("text", "first src", "first result", "English", "openai", "gpt-4o-mini");
        page.history.addEntry("text", "second src", "second result", "English", "ollama", "qwen2.5");
        page.view.requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(&page.view));

        auto* button = qobject_cast<QQuickItem*>(qmlContext(page.root())->objectForName("historyButton"));
        auto* popup = qmlContext(page.root())->objectForName("historyPopup");
        QVERIFY(button && popup);
        page.click(button);
        QTRY_VERIFY(popup->property("opened").toBool());

        // Search input is always visible when history is non-empty (even <= 5 entries).
        auto* contentItem = popup->property("contentItem").value<QQuickItem*>();
        QVERIFY(contentItem);
        auto* searchInput = qobject_cast<QQuickItem*>(qmlContext(contentItem)->objectForName("searchInput"));
        QVERIFY(searchInput && searchInput->isVisible());
        QTRY_VERIFY(searchInput->hasActiveFocus());

        // Ctrl+C copies the selected entry's translation directly.
        QTest::keyClick(&page.view, Qt::Key_C, Qt::ControlModifier);
        QTRY_COMPARE(page.clipboard.copied, QStringLiteral("second result"));

        // Model name search filters entries.
        searchInput->setProperty("text", QStringLiteral("gpt-4o"));
        QTRY_COMPARE(popup->property("filteredEntries").toList().size(), 1);
        searchInput->setProperty("text", QString());
        QTRY_COMPARE(popup->property("filteredEntries").toList().size(), 2);

        // Backspace during IME preedit must never delete a history entry.
        QInputMethodEvent preeditEvent(QStringLiteral("ni"), {});
        QCoreApplication::sendEvent(searchInput, &preeditEvent);
        QCOMPARE(searchInput->property("preeditText").toString(), QStringLiteral("ni"));
        QTest::keyClick(&page.view, Qt::Key_Backspace);
        QCoreApplication::processEvents();
        QCOMPARE(page.history.entries().size(), 2);

        // Clear preedit; Backspace with empty search deletes the selected entry immediately without confirmation.
        QInputMethodEvent clearPreedit(QString(), {});
        QCoreApplication::sendEvent(searchInput, &clearPreedit);
        QCOMPARE(searchInput->property("preeditText").toString(), QString());
        QTest::keyClick(&page.view, Qt::Key_Backspace);
        QTRY_COMPARE(page.history.entries().size(), 1);
        QCOMPARE(page.history.entries().first().toMap().value("result").toString(), QStringLiteral("first result"));
    }

    void hotkeyOcrHintFollowsAutoCopySetting() {
        Page page;
        page.setting.displayLanguage("en");
        page.setting.ocrAutoCopy(true);
        page.setting.updateConfig();
        page.open("SettingView");
        QVERIFY(QMetaObject::invokeMethod(page.root(), "reload"));
        QTRY_VERIFY(page.text("Local OCR only. Recognized text replaces the clipboard contents."));

        page.setting.ocrAutoCopy(false);
        QTRY_VERIFY(page.text("Local OCR only. Auto-copy to clipboard is off (change in Screenshot Translation)."));
    }

    void settingsReloadSkipsModelScanWhileFreshAndRefreshForces() {
        FakeChatServer server;
        QVERIFY(server.start());
        const QJsonDocument okBody(QJsonObject{{"models", QJsonArray{QJsonObject{{"name", "qwen2.5"}}}}});
        server.responses << ScriptedResponse{200, "OK", "application/json", okBody.toJson(QJsonDocument::Compact)}
                         << ScriptedResponse{200, "OK", "application/json", okBody.toJson(QJsonDocument::Compact)};

        QVERIFY(QDir().mkpath(profile()));
        QFile config(QDir(profile()).filePath("config.json"));
        QVERIFY(config.open(QIODevice::WriteOnly));
        config.write(QJsonDocument(QJsonObject{
            {"configVersion", 2},
            {"provider", "ollama"},
            {"ollamaApiServer", url(server)},
            {"ollamaModel", "qwen2.5"},
            {"displayLanguage", "en"}
        }).toJson());
        config.close();

        Page page;
        page.open("SettingView");
        QVERIFY(QMetaObject::invokeMethod(page.root(), "reload"));
        QTRY_COMPARE(server.receivedHeaders.size(), 1);

        // Reopening Settings while fresh skips automatic rescanning.
        QVERIFY(QMetaObject::invokeMethod(page.root(), "reload"));
        QTest::qWait(150);
        QCOMPARE(server.receivedHeaders.size(), 1);

        // Explicit Refresh still forces a fresh scan.
        auto* modelSection = qmlContext(page.root())->objectForName("modelSection");
        QVERIFY(modelSection);
        QMetaObject::invokeMethod(modelSection, "detectRequested");
        QTRY_COMPARE(server.receivedHeaders.size(), 2);
    }
};

QTEST_MAIN(TestAppFlows)
#include "tst_appflows.moc"
