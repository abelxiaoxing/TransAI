#include "vision/VisionTranslationService.h"

#include <QJsonArray>
#include <QJsonObject>

#include "providers/ProviderDefaults.h"
#include "providers/ProviderEndpointBuilder.h"
#include "providers/ProviderRequest.h"
#include "providers/ThinkingPolicy.h"
#include "vision/ImagePayloadBuilder.h"

namespace {
const char kVisionUnsupportedGuidance[] =
    "The selected model may not support image input. "
    "Open Settings and choose a vision-capable model for screenshot translation.";

QString effectiveTargetLanguage(const QString& targetLanguage)
{
    const QString trimmed = targetLanguage.trimmed();
    return trimmed.isEmpty() ? QStringLiteral("English") : trimmed;
}

bool isNonVisionClientError(const QString& errorMessage)
{
    const QString msg = errorMessage.toLower();
    return msg.contains(QLatin1String("api key"))
        || msg.contains(QLatin1String("apikey"))
        || msg.contains(QLatin1String("unauthorized"))
        || msg.contains(QLatin1String("authentication"))
        || msg.contains(QLatin1String("forbidden"))
        || msg.contains(QLatin1String("invalid token"))
        || msg.contains(QLatin1String("token expired"))
        || msg.contains(QLatin1String("account"))
        || msg.contains(QLatin1String("insufficient"))
        || msg.contains(QLatin1String("quota"))
        || msg.contains(QLatin1String("billing"))
        || msg.contains(QLatin1String("balance"))
        || msg.contains(QLatin1String("rate limit"))
        || msg.contains(QLatin1String("too many requests"))
        || msg.contains(QLatin1String("model not found"))
        || msg.contains(QLatin1String("does not exist"))
        || msg.contains(QLatin1String("no such model"))
        || msg.contains(QLatin1String("invalid model"))
        || msg.contains(QLatin1String("unknown model"))
        || msg.contains(QLatin1String("model is not available"))
        || msg.contains(QLatin1String("context length"))
        || msg.contains(QLatin1String("maximum context"))
        || msg.contains(QLatin1String("too large"))
        || msg.contains(QLatin1String("too big"))
        || msg.contains(QLatin1String("too small"))
        || msg.contains(QLatin1String("size limit"))
        || msg.contains(QLatin1String("exceeds"))
        || msg.contains(QLatin1String("dimension"))
        || msg.contains(QLatin1String("resolution"))
        || msg.contains(QLatin1String("content policy"))
        || msg.contains(QLatin1String("content_policy"))
        || msg.contains(QLatin1String("safety"))
        || msg.contains(QLatin1String("moderation"))
        || msg.contains(QLatin1String("sensitive"))
        || msg.contains(QLatin1String("region"))
        || msg.contains(QLatin1String("country"))
        || msg.contains(QLatin1String("territory"))
        || msg.contains(QStringLiteral("密钥"))
        || msg.contains(QStringLiteral("令牌"))
        || msg.contains(QStringLiteral("鉴权"))
        || msg.contains(QStringLiteral("认证"))
        || msg.contains(QStringLiteral("未授权"))
        || msg.contains(QStringLiteral("余额"))
        || msg.contains(QStringLiteral("额度"))
        || msg.contains(QStringLiteral("欠费"))
        || msg.contains(QStringLiteral("频率"))
        || msg.contains(QStringLiteral("限流"))
        || msg.contains(QStringLiteral("配额"))
        || msg.contains(QStringLiteral("模型不存在"))
        || msg.contains(QStringLiteral("无效的模型"))
        || msg.contains(QStringLiteral("未找到模型"))
        || msg.contains(QStringLiteral("无权访问"))
        || msg.contains(QStringLiteral("图片过大"))
        || msg.contains(QStringLiteral("图像过大"))
        || msg.contains(QStringLiteral("超出限制"))
        || msg.contains(QStringLiteral("敏感"))
        || msg.contains(QStringLiteral("违规"))
        || msg.contains(QStringLiteral("审核"))
        || msg.contains(QStringLiteral("上下文"));
}
} // namespace

VisionTranslationService::VisionTranslationService(QObject* parent)
    : StreamingChatClient(parent)
{
}

void VisionTranslationService::translateImage(const QImage& image, const QString& targetLanguage,
                                              const QString& provider, const QString& apiServer,
                                              const QString& apiKey, const QString& model,
                                              int maxImageWidth, int jpegQuality)
{
    setLastFailureVisionUnsupported(false);

    VisionRequest request;
    request.targetLanguage = effectiveTargetLanguage(targetLanguage);
    request.provider = ProviderDefaults::normalizedProviderName(provider);
    request.apiServer = apiServer;
    if (request.apiServer.trimmed().isEmpty()) {
        request.apiServer = ProviderDefaults::defaultApiServerForProvider(request.provider);
    }
    request.apiKey = apiKey;
    request.model = model.trimmed();

    if (image.isNull()) {
        failValidation(QStringLiteral("No screenshot image was provided"));
        return;
    }
    if (request.model.isEmpty()) {
        failValidation(QStringLiteral("Please select a model"));
        return;
    }
    if (!ProviderDefaults::isOllamaProvider(request.provider) && !ProviderDefaults::isPlausibleApiKey(request.apiKey)) {
        failValidation(ProviderDefaults::apiKeyErrorMessage());
        return;
    }

    const ImagePayloadResult payload = ImagePayloadBuilder::buildDataUrl(
        image, maxImageWidth, jpegQuality);
    if (!payload.ok) {
        failValidation(payload.error);
        return;
    }
    request.imageDataUrl = payload.dataUrl;

    startRequest(buildPendingRequest(request));
}

VisionTranslationService::PendingRequest VisionTranslationService::buildPendingRequest(const VisionRequest& request) const
{
    // Same automatic thinking suppression as the text path; translation is a
    // deterministic task, so the prompt-level direct-answer hint is always on.
    ThinkingPolicy thinkingPolicy = ThinkingPolicyBuilder::build(
        request.provider, request.apiServer, request.model);
    thinkingPolicy.directAnswerHint = true;

    PendingRequest pending;
    pending.networkRequest = ProviderRequest::json(
        ProviderEndpointBuilder::buildChatCompletionUrl(request.apiServer, request.provider), request.provider, request.apiKey);

    // Vision instruction lives in this module on purpose: image payloads
    // never go through PromptBuilder (text-only).
    QString systemPrompt = QStringLiteral(
        "Extract the text from the image and translate it into %1. "
        "Preserve the original line breaks and layout. Only return the translated result; "
        "do not describe the image, do not add explanations. "
        "If the image contains no readable text, reply with a single line: [no text recognized]")
        .arg(request.targetLanguage);
    if (thinkingPolicy.noThinkTag) {
        systemPrompt += QStringLiteral(" /no_think");
    }
    if (thinkingPolicy.directAnswerHint) {
        systemPrompt += QStringLiteral(
            " Respond directly with the final answer only. "
            "Do not show any thinking, reasoning, chain-of-thought or analysis steps.");
    }

    QJsonObject userText;
    userText.insert(QStringLiteral("type"), QStringLiteral("text"));
    userText.insert(QStringLiteral("text"), QStringLiteral("Translate the text in this image."));

    QJsonObject imageUrl;
    imageUrl.insert(QStringLiteral("url"), QString::fromLatin1(request.imageDataUrl));
    QJsonObject imageContent;
    imageContent.insert(QStringLiteral("type"), QStringLiteral("image_url"));
    imageContent.insert(QStringLiteral("image_url"), imageUrl);

    QJsonObject systemMessage;
    systemMessage.insert(QStringLiteral("role"), QStringLiteral("system"));
    systemMessage.insert(QStringLiteral("content"), systemPrompt);
    QJsonObject userMessage;
    userMessage.insert(QStringLiteral("role"), QStringLiteral("user"));
    userMessage.insert(QStringLiteral("content"), QJsonArray{userText, imageContent});

    const QJsonArray messages{systemMessage, userMessage};

    pending.body.insert(QStringLiteral("model"), request.model);
    pending.body.insert(QStringLiteral("stream"), true);
    for (auto it = thinkingPolicy.bodyParams.constBegin(); it != thinkingPolicy.bodyParams.constEnd(); ++it) {
        pending.body.insert(it.key(), it.value());
    }
    pending.body.insert(QStringLiteral("messages"), messages);

    // Transparent-retry fallback for endpoints that reject the thinking
    // fields: identical body minus those fields (equal when none were added).
    pending.bodyWithoutThinking = pending.body;
    for (auto it = thinkingPolicy.bodyParams.constBegin(); it != thinkingPolicy.bodyParams.constEnd(); ++it) {
        pending.bodyWithoutThinking.remove(it.key());
    }

    return pending;
}

void VisionTranslationService::setLastFailureVisionUnsupported(bool unsupported)
{
    if (m_lastFailureVisionUnsupported == unsupported) {
        return;
    }
    m_lastFailureVisionUnsupported = unsupported;
    emit lastFailureVisionUnsupportedChanged();
}

void VisionTranslationService::onTerminalFailure(const QString& rawError, int httpStatus)
{
    const bool isAuthOrQuotaError = httpStatus == 401 || httpStatus == 402
        || httpStatus == 403 || httpStatus == 429;
    // Only 415/422 are narrow payload-schema status codes; HTTP 400 is used
    // broadly for unrelated client/business errors (image too large, policy
    // filters, bad model, Chinese gateway errors) and must carry an explicit
    // vision/content-array rejection to avoid poisoning the persistent cache.
    const bool isStrictSchemaStatus = httpStatus == 415 || httpStatus == 422;
    const bool nonVisionError = isNonVisionClientError(rawError);
    const bool explicitVisionRejection = !nonVisionError && isVisionUnsupportedError(rawError);
    const bool likelySchemaRejection = isStrictSchemaStatus && !nonVisionError;
    const bool unsupported = responseData().isEmpty()
        && httpStatus > 0
        && !isAuthOrQuotaError
        && (explicitVisionRejection || likelySchemaRejection);
    setLastFailureVisionUnsupported(unsupported);
}

QString VisionTranslationService::decorateFailureMessage(const QString& error) const
{
    // Turn raw "image not supported" API errors into guidance.
    if (m_lastFailureVisionUnsupported || isVisionUnsupportedError(error)) {
        return QStringLiteral("%1\n\n%2").arg(QLatin1String(kVisionUnsupportedGuidance), error);
    }
    return error;
}

bool VisionTranslationService::isVisionUnsupportedError(const QString& errorMessage)
{
    const QString msg = errorMessage.toLower();
    if (msg.isEmpty() || isNonVisionClientError(errorMessage)) {
        return false;
    }

    // 1. Direct text-only / missing-mmproj statements (llama.cpp, LM Studio,
    //    Ollama, vLLM, OpenRouter, One-API and Chinese gateways).
    if (msg.contains(QLatin1String("mmproj"))
        || msg.contains(QLatin1String("text-only"))
        || msg.contains(QLatin1String("text only"))
        || msg.contains(QLatin1String("only accepts text"))
        || msg.contains(QLatin1String("only supports text"))
        || msg.contains(QLatin1String("not a vision model"))
        || msg.contains(QLatin1String("not a multimodal"))
        || msg.contains(QLatin1String("missing vision"))
        || msg.contains(QLatin1String("no vision"))
        || msg.contains(QStringLiteral("仅支持文本"))
        || msg.contains(QStringLiteral("纯文本模型"))) {
        return true;
    }

    // 2. OpenAI / DeepSeek / vLLM / Go / serde rejections of multimodal content arrays.
    const bool mentionsContentField = msg.contains(QLatin1String("content"))
        || msg.contains(QLatin1String("messages"));
    const bool rejectsContentArray = msg.contains(QLatin1String("expected a string"))
        || msg.contains(QLatin1String("expected string"))
        || msg.contains(QLatin1String("must be a string"))
        || msg.contains(QLatin1String("should be a string"))
        || msg.contains(QLatin1String("cannot unmarshal array"))
        || msg.contains(QLatin1String("unmarshal array"))
        || msg.contains(QLatin1String("invalid content type"))
        || msg.contains(QLatin1String("unsupported content type"))
        || msg.contains(QLatin1String("untagged enum"));
    if (mentionsContentField && rejectsContentArray) {
        return true;
    }
    if (msg.contains(QLatin1String("image_url"))
        && (msg.contains(QLatin1String("expected"))
            || msg.contains(QLatin1String("variant"))
            || msg.contains(QLatin1String("unsupported"))
            || msg.contains(QLatin1String("not support"))
            || msg.contains(QLatin1String("invalid"))
            || msg.contains(QLatin1String("unknown"))
            || msg.contains(QStringLiteral("不支持")))) {
        return true;
    }

    // 3. General image / vision / multimodal rejection wording.
    const bool mentionsImage = msg.contains(QLatin1String("image"))
        || msg.contains(QLatin1String("vision"))
        || msg.contains(QLatin1String("multimodal"))
        || msg.contains(QLatin1String("modalit"))
        || msg.contains(QStringLiteral("图片"))
        || msg.contains(QStringLiteral("图像"))
        || msg.contains(QStringLiteral("视觉"))
        || msg.contains(QStringLiteral("多模态"));
    const bool mentionsRejection = msg.contains(QLatin1String("not support"))
        || msg.contains(QLatin1String("unsupported"))
        || msg.contains(QLatin1String("doesn't support"))
        || msg.contains(QLatin1String("does not support"))
        || msg.contains(QLatin1String("no endpoints found that support"))
        || msg.contains(QLatin1String("only supported by"))
        || msg.contains(QLatin1String("invalid"))
        || msg.contains(QLatin1String("unable"))
        || msg.contains(QLatin1String("cannot"))
        || msg.contains(QLatin1String("can't"))
        || msg.contains(QLatin1String("not allowed"))
        || msg.contains(QLatin1String("not accept"))
        || msg.contains(QLatin1String("doesn't accept"))
        || msg.contains(QLatin1String("does not accept"))
        || msg.contains(QLatin1String("not enabled"))
        || msg.contains(QLatin1String("not loaded"))
        || msg.contains(QLatin1String("not available"))
        || msg.contains(QLatin1String("unrecognized"))
        || msg.contains(QLatin1String("unknown"))
        || msg.contains(QLatin1String("not a "))
        || msg.contains(QLatin1String("failed to process"))
        || msg.contains(QLatin1String("fail to process"))
        || msg.contains(QStringLiteral("不支持"))
        || msg.contains(QStringLiteral("无法处理"))
        || msg.contains(QStringLiteral("不能处理"))
        || msg.contains(QStringLiteral("不可用"))
        || msg.contains(QStringLiteral("无效"));
    return mentionsImage && mentionsRejection;
}
