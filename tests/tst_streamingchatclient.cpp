#include <QtTest>

#include <QImage>

#include "ScriptedHttpServer.h"
#include "translation/TranslationService.h"
#include "vision/VisionTranslationService.h"

// Exercises StreamingChatClient end-to-end through its TranslationService
// subclass against a scripted in-process HTTP server: SSE streaming, the
// thinking-params rejection retry, error mapping and abort semantics.

namespace {

QByteArray sseDelta(const QString& content)
{
    return "data: {\"choices\":[{\"delta\":{\"content\":\"" + content.toUtf8() + "\"}}]}\n\n";
}

void translateOllama(TranslationService& service, const QString& apiServer,
                     const QString& text = QStringLiteral("hello"))
{
    service.translate(text, QStringLiteral("English"), QStringLiteral("ollama"),
                      apiServer, QString(), QStringLiteral("qwen3"));
}

} // namespace

class TestStreamingChatClient : public QObject
{
    Q_OBJECT

private slots:
    void streamsContentToFinished();
    void incompleteFinish_data();
    void incompleteFinish();
    void interruptIncompleteReply_data();
    void interruptIncompleteReply();
    void retriesWithoutThinkingParamsOnRejection();
    void remembersLowestSupportedEffortOnlyAfterSuccess();
    void surfacesServerErrorPayload();
    void mapsUnparseableServerError();
    void abortEmitsStopped();
    void rejectsEmptyTextWithoutRequest();
    void visionRequestBodyCarriesImageAndPrompt();
    void visionUnsupportedErrorRecognition();
    void visionFailureFlagDistinguishesRejectionFromAuthAndServerErrors();
};

void TestStreamingChatClient::streamsContentToFinished()
{
    FakeChatServer server;
    QVERIFY(server.start());
    server.responses << ScriptedResponse{ 200, "OK", "text/event-stream",
        sseDelta(QStringLiteral("Hello")) + sseDelta(QStringLiteral(" world")) + "data: [DONE]\n\n", false };

    TranslationService service;
    QSignalSpy startedSpy(&service, &TranslationService::translationStarted);
    QSignalSpy finishedSpy(&service, &TranslationService::translationFinished);
    QSignalSpy failedSpy(&service, &TranslationService::translationFailed);

    translateOllama(service, QStringLiteral("http://127.0.0.1:%1").arg(server.port()));

    QTRY_VERIFY_WITH_TIMEOUT(finishedSpy.count() == 1, 5000);
    QCOMPARE(startedSpy.count(), 1);
    QCOMPARE(failedSpy.count(), 0);
    QCOMPARE(finishedSpy.takeFirst().at(0).toString(), QStringLiteral("Hello world"));
    QCOMPARE(server.receivedBodies.size(), 1);
    QVERIFY(!service.isRequesting());
}

void TestStreamingChatClient::incompleteFinish_data()
{
    QTest::addColumn<QByteArray>("body");
    QTest::addColumn<QString>("partial");
    QTest::addColumn<QString>("reason");
    QTest::addColumn<bool>("useVision");
    const QString limit = QStringLiteral("Translation incomplete: the model reached its output limit");
    const QString filter = QStringLiteral("Translation incomplete: the provider filtered the response");
    QTest::newRow("text with final delta")
        << (sseDelta("one") + R"(data: {"choices":[{"delta":{"content":" two<"},"finish_reason":"length"}]})"
            + "\n\ndata: [DONE]\n\n") << QStringLiteral("one two<") << limit << false;
    QTest::newRow("separate vision filter")
        << (sseDelta("visible") + R"(data: {"choices":[{"delta":{},"finish_reason":"content_filter"}]})")
        << QStringLiteral("visible") << filter << true;
    QTest::newRow("empty filter")
        << QByteArray("data: {\"choices\":[{\"finish_reason\":\"content_filter\"}]}\n\ndata: [DONE]\n\n")
        << QString() << filter << false;
}

void TestStreamingChatClient::incompleteFinish()
{
    QFETCH(QByteArray, body);
    QFETCH(QString, partial);
    QFETCH(QString, reason);
    QFETCH(bool, useVision);
    FakeChatServer server;
    QVERIFY(server.start());
    server.responses << ScriptedResponse{200, "OK", "text/event-stream", body, false}
                     << ScriptedResponse{200, "OK", "text/event-stream", sseDelta("next"), false};
    const QString endpoint = QStringLiteral("http://127.0.0.1:%1").arg(server.port());
    TranslationService text;
    VisionTranslationService vision;
    StreamingChatClient* client = useVision ? static_cast<StreamingChatClient*>(&vision) : &text;
    QSignalSpy incomplete(client, &StreamingChatClient::translationIncomplete);
    QSignalSpy finished(client, &StreamingChatClient::translationFinished);
    QSignalSpy failed(client, &StreamingChatClient::translationFailed);
    QSignalSpy stopped(client, &StreamingChatClient::translationStopped);

    auto translate = [&] {
        if (useVision) {
            QImage image(32, 24, QImage::Format_RGB32);
            image.fill(Qt::white);
            vision.translateImage(image, QStringLiteral("English"), QStringLiteral("ollama"),
                                  endpoint, {}, QStringLiteral("llava"), 1600, 85);
        } else {
            translateOllama(text, endpoint);
        }
    };
    // Starting from the terminal callback must not lose the new reply to
    // cleanup for the old one, nor replay the old answer as a success.
    connect(client, &StreamingChatClient::translationIncomplete, this, [&] {
        QVERIFY(!client->isRequesting());
        QCOMPARE(client->responseData(), partial);
        translate();
    });
    translate();
    QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 5000);
    QCOMPARE(incomplete.count(), 1);
    QCOMPARE(incomplete.first().at(0).toString(), partial);
    QCOMPARE(incomplete.first().at(1).toString(), reason);
    QCOMPARE(finished.first().at(0).toString(), QStringLiteral("next"));
    QCOMPARE(failed.count(), 0);
    QCOMPARE(stopped.count(), 0);
    QCOMPARE(server.receivedBodies.size(), 2);
}

void TestStreamingChatClient::interruptIncompleteReply_data()
{
    QTest::addColumn<bool>("replace");
    QTest::newRow("cancel") << false;
    QTest::newRow("replace") << true;
}

void TestStreamingChatClient::interruptIncompleteReply()
{
    QFETCH(bool, replace);
    FakeChatServer server;
    QVERIFY(server.start());
    server.responses << ScriptedResponse{200, "OK", "text/event-stream",
                        "data: {\"choices\":[{\"delta\":{\"content\":\"old\"},\"finish_reason\":\"length\"}]}\n\n", false}
                     << ScriptedResponse{200, "OK", "text/event-stream", sseDelta("new"), false};
    TranslationService service;
    const QString endpoint = QStringLiteral("http://127.0.0.1:%1").arg(server.port());
    QSignalSpy incomplete(&service, &StreamingChatClient::translationIncomplete);
    QSignalSpy finished(&service, &StreamingChatClient::translationFinished);
    QSignalSpy failed(&service, &StreamingChatClient::translationFailed);
    QSignalSpy stopped(&service, &StreamingChatClient::translationStopped);
    connect(&service, &StreamingChatClient::responseDataChanged, this, [&] {
        if (service.responseData() == QStringLiteral("old")) {
            if (replace) {
                translateOllama(service, endpoint);
            } else {
                service.abort();
            }
        }
    });
    translateOllama(service, endpoint);
    if (replace) {
        QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 5000);
        QCOMPARE(finished.first().at(0).toString(), QStringLiteral("new"));
        QCOMPARE(stopped.count(), 0);
    } else {
        QTRY_COMPARE_WITH_TIMEOUT(stopped.count(), 1, 5000);
        QCOMPARE(finished.count(), 0);
    }
    QCOMPARE(incomplete.count(), 0);
    QCOMPARE(failed.count(), 0);
    QVERIFY(!service.isRequesting());
}

void TestStreamingChatClient::retriesWithoutThinkingParamsOnRejection()
{
    FakeChatServer server;
    QVERIFY(server.start());
    // A strict OpenAI-compatible relay rejects the Ollama effort field.
    server.responses << ScriptedResponse{ 400, "Bad Request", "application/json",
        "{\"error\":{\"message\":\"unknown parameter: reasoning_effort\"}}", false }
                     << ScriptedResponse{ 200, "OK", "text/event-stream",
        sseDelta(QStringLiteral("Hi")) + "data: [DONE]\n\n", false };

    TranslationService service;
    QSignalSpy startedSpy(&service, &TranslationService::translationStarted);
    QSignalSpy finishedSpy(&service, &TranslationService::translationFinished);
    QSignalSpy failedSpy(&service, &TranslationService::translationFailed);

    translateOllama(service, QStringLiteral("http://127.0.0.1:%1").arg(server.port()));

    QTRY_VERIFY_WITH_TIMEOUT(finishedSpy.count() == 1, 5000);
    QCOMPARE(failedSpy.count(), 0);
    // Exactly one user-facing request: started fires once despite the resend.
    QCOMPARE(startedSpy.count(), 1);
    QCOMPARE(finishedSpy.takeFirst().at(0).toString(), QStringLiteral("Hi"));

    QCOMPARE(server.receivedBodies.size(), 2);
    const QJsonObject firstBody = QJsonDocument::fromJson(server.receivedBodies.at(0)).object();
    const QJsonObject retryBody = QJsonDocument::fromJson(server.receivedBodies.at(1)).object();
    QCOMPARE(firstBody.value("reasoning_effort").toString(), "none");
    QVERIFY(!retryBody.contains(QStringLiteral("reasoning_effort")));
    // Everything else (messages included) is identical between the attempts.
    QCOMPARE(retryBody.value(QStringLiteral("messages")), firstBody.value(QStringLiteral("messages")));
}

void TestStreamingChatClient::remembersLowestSupportedEffortOnlyAfterSuccess()
{
    FakeChatServer server;
    QVERIFY(server.start());
    const QString endpoint = QStringLiteral("http://127.0.0.1:%1").arg(server.port());
    const QByteArray error = R"({"error":{"message":"Unsupported value: reasoning_effort. Supported values: low, minimal, high"}})";
    const ScriptedResponse ok{200, "OK", "text/event-stream", sseDelta("Hi") + "data: [DONE]\n\n", false};
    server.responses << ScriptedResponse{401, "Unauthorized", "application/json", error, false}
                     << ScriptedResponse{400, "Bad Request", "application/json", error, false}
                     << ok << ok << ok;
    TranslationService text;
    QSignalSpy failed(&text, &TranslationService::translationFailed);
    QSignalSpy finished(&text, &TranslationService::translationFinished);
    auto submit = [&](const QString& model) { text.translate("hi", "English", "ollama", endpoint, "", model); };
    submit("model-a");
    QTRY_COMPARE(failed.count(), 1);
    QCOMPARE(server.receivedBodies.size(), 1);
    submit("model-a");
    QTRY_COMPARE(finished.count(), 1);
    VisionTranslationService vision;
    QSignalSpy visionFinished(&vision, &VisionTranslationService::translationFinished);
    QImage image(16, 16, QImage::Format_RGB32);
    image.fill(Qt::black);
    vision.translateImage(image, "English", "ollama", endpoint, "", "model-a", 1600, 85);
    QTRY_COMPARE(visionFinished.count(), 1);
    submit("model-b");
    QTRY_COMPARE(finished.count(), 2);
    QCOMPARE(server.receivedBodies.size(), 5);
    const auto effort = [&](int i) {
        return QJsonDocument::fromJson(server.receivedBodies.at(i)).object().value("reasoning_effort").toString();
    };
    QCOMPARE(effort(1), "none");
    QCOMPARE(effort(2), "minimal");
    QCOMPARE(effort(3), "minimal");
    QCOMPARE(effort(4), "none");
}

void TestStreamingChatClient::surfacesServerErrorPayload()
{
    FakeChatServer server;
    QVERIFY(server.start());
    server.responses << ScriptedResponse{ 500, "Internal Server Error", "application/json",
        "{\"error\":{\"message\":\"backend exploded\"}}", false };

    TranslationService service;
    QSignalSpy finishedSpy(&service, &TranslationService::translationFinished);
    QSignalSpy failedSpy(&service, &TranslationService::translationFailed);

    translateOllama(service, QStringLiteral("http://127.0.0.1:%1").arg(server.port()));

    QTRY_VERIFY_WITH_TIMEOUT(failedSpy.count() == 1, 5000);
    QCOMPARE(finishedSpy.count(), 0);
    // The server's own payload message wins over the generic mapping.
    QCOMPARE(failedSpy.takeFirst().at(0).toString(), QStringLiteral("backend exploded"));
    QVERIFY(!service.isRequesting());
}

void TestStreamingChatClient::mapsUnparseableServerError()
{
    FakeChatServer server;
    QVERIFY(server.start());
    server.responses << ScriptedResponse{ 500, "Internal Server Error", "text/html",
        "<html>oops</html>", false };

    TranslationService service;
    QSignalSpy failedSpy(&service, &TranslationService::translationFailed);

    translateOllama(service, QStringLiteral("http://127.0.0.1:%1").arg(server.port()));

    QTRY_VERIFY_WITH_TIMEOUT(failedSpy.count() == 1, 5000);
    QCOMPARE(failedSpy.takeFirst().at(0).toString(),
             QStringLiteral("Server error: the API server failed to handle the request"));
}

void TestStreamingChatClient::abortEmitsStopped()
{
    FakeChatServer server;
    QVERIFY(server.start());
    server.responses << ScriptedResponse{ 200, "OK", "text/event-stream", QByteArray(), /*hang=*/true };

    TranslationService service;
    QSignalSpy finishedSpy(&service, &TranslationService::translationFinished);
    QSignalSpy failedSpy(&service, &TranslationService::translationFailed);
    QSignalSpy stoppedSpy(&service, &TranslationService::translationStopped);

    translateOllama(service, QStringLiteral("http://127.0.0.1:%1").arg(server.port()));
    QTRY_VERIFY_WITH_TIMEOUT(server.receivedBodies.size() == 1, 5000);
    QVERIFY(service.isRequesting());

    service.abort();
    QTRY_VERIFY_WITH_TIMEOUT(stoppedSpy.count() == 1, 5000);
    QVERIFY(!service.isRequesting());
    QTest::qWait(200); // no terminal signal may follow the stop
    QCOMPARE(finishedSpy.count(), 0);
    QCOMPARE(failedSpy.count(), 0);
}

void TestStreamingChatClient::rejectsEmptyTextWithoutRequest()
{
    FakeChatServer server;
    QVERIFY(server.start());

    TranslationService service;
    QSignalSpy startedSpy(&service, &TranslationService::translationStarted);
    QSignalSpy failedSpy(&service, &TranslationService::translationFailed);

    translateOllama(service, QStringLiteral("http://127.0.0.1:%1").arg(server.port()),
                    QStringLiteral("   "));

    QCOMPARE(failedSpy.count(), 1);
    QCOMPARE(startedSpy.count(), 0);
    QCOMPARE(failedSpy.takeFirst().at(0).toString(), QStringLiteral("Please enter text to translate"));
    QTest::qWait(200);
    QCOMPARE(server.receivedBodies.size(), 0);
}

void TestStreamingChatClient::visionRequestBodyCarriesImageAndPrompt()
{
    FakeChatServer server;
    QVERIFY(server.start());
    server.responses << ScriptedResponse{ 200, "OK", "text/event-stream",
        sseDelta(QStringLiteral("Hallo")) + "data: [DONE]\n\n", false };

    QImage image(64, 48, QImage::Format_RGB32);
    image.fill(Qt::darkGreen);

    VisionTranslationService service;
    QSignalSpy finishedSpy(&service, &VisionTranslationService::translationFinished);
    QSignalSpy failedSpy(&service, &VisionTranslationService::translationFailed);

    service.translateImage(image, QStringLiteral("English"), QStringLiteral("ollama"),
                           QStringLiteral("http://127.0.0.1:%1").arg(server.port()),
                           QString(), QStringLiteral("llava"), 1600, 85);

    QTRY_VERIFY_WITH_TIMEOUT(finishedSpy.count() == 1, 5000);
    QCOMPARE(failedSpy.count(), 0);
    QCOMPARE(server.receivedBodies.size(), 1);

    // The multimodal body is assembled in VisionTranslationService, not in
    // PromptBuilder: lock down the parts the API contract depends on.
    const QJsonObject body = QJsonDocument::fromJson(server.receivedBodies.at(0)).object();
    const QJsonArray messages = body.value(QStringLiteral("messages")).toArray();
    QVERIFY(messages.size() >= 2);

    const QJsonObject systemMessage = messages.at(0).toObject();
    QCOMPARE(systemMessage.value(QStringLiteral("role")).toString(), QStringLiteral("system"));
    QVERIFY(systemMessage.value(QStringLiteral("content")).toString()
                .contains(QStringLiteral("Extract the text from the image")));

    const QJsonArray userContent = messages.at(1).toObject().value(QStringLiteral("content")).toArray();
    bool foundImagePart = false;
    for (const QJsonValue& part : userContent) {
        const QJsonObject object = part.toObject();
        if (object.value(QStringLiteral("type")).toString() != QStringLiteral("image_url")) {
            continue;
        }
        foundImagePart = true;
        const QString url = object.value(QStringLiteral("image_url")).toObject()
                                .value(QStringLiteral("url")).toString();
        QVERIFY(url.startsWith(QStringLiteral("data:image/jpeg;base64,")));
        QVERIFY(url.size() > 100); // payload really attached
    }
    QVERIFY(foundImagePart);
    QCOMPARE(body.value(QStringLiteral("model")).toString(), QStringLiteral("llava"));
}

void TestStreamingChatClient::visionUnsupportedErrorRecognition()
{
    const QStringList unsupportedMessages = {
        QStringLiteral("Invalid content type. image_url is only supported by certain models."),
        QStringLiteral("Invalid value for 'content': expected a string, got an array."),
        QStringLiteral("Failed to deserialize the JSON body: messages[1]: data did not match any variant of untagged enum ChatCompletionRequestMessageContent"),
        QStringLiteral("unknown variant `image_url`, expected `text`"),
        QStringLiteral("registry.ollama.ai/library/llama3.1:8b does not support images"),
        QStringLiteral("Cannot handle image input: mmproj is not loaded"),
        QStringLiteral("No endpoints found that support image input"),
        QStringLiteral("Model LocalModel is not a multimodal model"),
        QStringLiteral("This is a text-only model"),
        QStringLiteral("messages.1.content must be a string"),
        QStringLiteral("json: cannot unmarshal array into Go struct field ChatMessage.content of type string"),
        QStringLiteral("该模型不支持图片输入"),
        QStringLiteral("当前模型仅支持文本"),
    };
    for (const QString& msg : unsupportedMessages) {
        QVERIFY2(VisionTranslationService::isVisionUnsupportedError(msg), qPrintable(msg));
    }

    const QStringList unrelatedMessages = {
        QStringLiteral("Invalid API key"),
        QStringLiteral("Invalid API key for vision endpoint"),
        QStringLiteral("Rate limit exceeded"),
        QStringLiteral("Insufficient quota"),
        QStringLiteral("backend exploded"),
        QStringLiteral("The image is too large"),
        QStringLiteral("Invalid image: image size exceeds limit"),
        QStringLiteral("模型不存在"),
        QStringLiteral("余额不足"),
        QStringLiteral("内容包含敏感信息"),
        QStringLiteral("Translation timed out: no data from the server"),
    };
    for (const QString& msg : unrelatedMessages) {
        QVERIFY2(!VisionTranslationService::isVisionUnsupportedError(msg), qPrintable(msg));
    }
}

void TestStreamingChatClient::visionFailureFlagDistinguishesRejectionFromAuthAndServerErrors()
{
    FakeChatServer server;
    QVERIFY(server.start());
    server.responses
        << ScriptedResponse{ 400, "Bad Request", "application/json",
            "{\"error\":{\"message\":\"Cannot handle image input: mmproj is not loaded\"}}", false }
        << ScriptedResponse{ 422, "Unprocessable Entity", "application/json",
            "{\"error\":{\"message\":\"Invalid request body\"}}", false }
        << ScriptedResponse{ 400, "Bad Request", "application/json",
            "{\"error\":{\"message\":\"model 'LocalModel' does not exist\"}}", false }
        << ScriptedResponse{ 400, "Bad Request", "application/json",
            "{\"error\":{\"message\":\"The image is too large\"}}", false }
        << ScriptedResponse{ 400, "Bad Request", "application/json",
            "{\"error\":{\"message\":\"余额不足\"}}", false }
        << ScriptedResponse{ 400, "Bad Request", "application/json",
            "{\"error\":{\"message\":\"Bad Request\"}}", false }
        << ScriptedResponse{ 401, "Unauthorized", "application/json",
            "{\"error\":{\"message\":\"Invalid API key for vision endpoint\"}}", false }
        << ScriptedResponse{ 500, "Internal Server Error", "application/json",
            "{\"error\":{\"message\":\"backend exploded\"}}", false }
        << ScriptedResponse{ 200, "OK", "text/event-stream",
            sseDelta(QStringLiteral("ok")) + "data: [DONE]\n\n", false };

    const QString endpoint = QStringLiteral("http://127.0.0.1:%1").arg(server.port());
    QImage image(32, 24, QImage::Format_RGB32);
    image.fill(Qt::white);

    VisionTranslationService service;
    QSignalSpy failedSpy(&service, &StreamingChatClient::translationFailed);
    QSignalSpy finishedSpy(&service, &StreamingChatClient::translationFinished);

    // 1. Clean HTTP 400 vision rejection -> flag is true.
    service.translateImage(image, QStringLiteral("English"), QStringLiteral("ollama"),
                           endpoint, {}, QStringLiteral("LocalModel"), 1600, 85);
    QTRY_COMPARE_WITH_TIMEOUT(failedSpy.count(), 1, 5000);
    QVERIFY(service.lastFailureVisionUnsupported());

    // 2. Generic HTTP 422 schema rejection on multimodal payload -> flag is true.
    service.translateImage(image, QStringLiteral("English"), QStringLiteral("ollama"),
                           endpoint, {}, QStringLiteral("LocalModel"), 1600, 85);
    QTRY_COMPARE_WITH_TIMEOUT(failedSpy.count(), 2, 5000);
    QVERIFY(service.lastFailureVisionUnsupported());

    // 3. HTTP 400 "model does not exist" -> not a vision-only rejection.
    service.translateImage(image, QStringLiteral("English"), QStringLiteral("ollama"),
                           endpoint, {}, QStringLiteral("LocalModel"), 1600, 85);
    QTRY_COMPARE_WITH_TIMEOUT(failedSpy.count(), 3, 5000);
    QVERIFY(!service.lastFailureVisionUnsupported());

    // 4. HTTP 400 "The image is too large" -> must not poison cache.
    service.translateImage(image, QStringLiteral("English"), QStringLiteral("ollama"),
                           endpoint, {}, QStringLiteral("LocalModel"), 1600, 85);
    QTRY_COMPARE_WITH_TIMEOUT(failedSpy.count(), 4, 5000);
    QVERIFY(!service.lastFailureVisionUnsupported());

    // 5. HTTP 400 Chinese billing/quota error -> must not poison cache.
    service.translateImage(image, QStringLiteral("English"), QStringLiteral("ollama"),
                           endpoint, {}, QStringLiteral("LocalModel"), 1600, 85);
    QTRY_COMPARE_WITH_TIMEOUT(failedSpy.count(), 5, 5000);
    QVERIFY(!service.lastFailureVisionUnsupported());

    // 6. Generic HTTP 400 without vision/schema wording -> must not poison cache.
    service.translateImage(image, QStringLiteral("English"), QStringLiteral("ollama"),
                           endpoint, {}, QStringLiteral("LocalModel"), 1600, 85);
    QTRY_COMPARE_WITH_TIMEOUT(failedSpy.count(), 6, 5000);
    QVERIFY(!service.lastFailureVisionUnsupported());

    // 7. HTTP 401 -> never treated as vision-unsupported even if wording mentions "vision".
    service.translateImage(image, QStringLiteral("English"), QStringLiteral("ollama"),
                           endpoint, {}, QStringLiteral("LocalModel"), 1600, 85);
    QTRY_COMPARE_WITH_TIMEOUT(failedSpy.count(), 7, 5000);
    QVERIFY(!service.lastFailureVisionUnsupported());

    // 8. Generic HTTP 500 -> flag is false.
    service.translateImage(image, QStringLiteral("English"), QStringLiteral("ollama"),
                           endpoint, {}, QStringLiteral("LocalModel"), 1600, 85);
    QTRY_COMPARE_WITH_TIMEOUT(failedSpy.count(), 8, 5000);
    QVERIFY(!service.lastFailureVisionUnsupported());

    // 9. Subsequent success clears flag.
    service.translateImage(image, QStringLiteral("English"), QStringLiteral("ollama"),
                           endpoint, {}, QStringLiteral("LocalModel"), 1600, 85);
    QTRY_COMPARE_WITH_TIMEOUT(finishedSpy.count(), 1, 5000);
    QVERIFY(!service.lastFailureVisionUnsupported());
}

QTEST_GUILESS_MAIN(TestStreamingChatClient)
#include "tst_streamingchatclient.moc"
