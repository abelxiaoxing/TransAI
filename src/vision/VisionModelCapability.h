#ifndef VISION_MODEL_CAPABILITY_H
#define VISION_MODEL_CAPABILITY_H

#include <QString>

// Runtime-learned vision capability and screenshot routing policy.
//
// Model names are intentionally NEVER inspected heuristically: custom aliases,
// local servers (e.g. "LocalModel") and relays frequently don't match vendor
// naming patterns. In auto mode TransAI tries vision first, learns whether the
// endpoint/model accepts image input from the actual response, persists that
// fact per (provider, server, model), and routes directly on subsequent runs.
namespace VisionModelCapability {

enum class LearnedSupport {
    Unknown,
    Supported,
    Unsupported,
};

enum class ScreenshotRoute {
    // Send image to VisionTranslationService without OCR fallback.
    VisionOnly,
    // Send image to VisionTranslationService; if the endpoint rejects image
    // input before streaming content, record Unsupported and transparently
    // fall back to local OCR.
    VisionWithOcrFallback,
    // Run local OCR and translate the recognized text directly.
    OcrOnly,
};

inline QString normalizeServerKey(const QString& apiServer)
{
    QString normServer = apiServer.trimmed().toLower();
    while (normServer.endsWith(QLatin1Char('/'))) {
        normServer.chop(1);
    }
    static constexpr const char* kSuffixes[] = {
        "/v1/chat/completions",
        "/chat/completions",
        "/v1/models",
        "/models",
        "/api/tags",
        "/api/chat",
        "/chat",
        "/v1",
    };
    for (const char* suffix : kSuffixes) {
        const QLatin1String s(suffix);
        if (normServer.endsWith(s)) {
            normServer.chop(s.size());
            break;
        }
    }
    while (normServer.endsWith(QLatin1Char('/'))) {
        normServer.chop(1);
    }
    return normServer;
}

inline QString serverKeyPrefix(const QString& provider, const QString& apiServer)
{
    return provider.trimmed().toLower() + QLatin1Char('\n')
        + normalizeServerKey(apiServer) + QLatin1Char('\n');
}

inline QString cacheKey(const QString& provider, const QString& apiServer, const QString& modelId)
{
    const QString normModel = modelId.trimmed().toLower();
    if (normModel.isEmpty()) {
        return {};
    }
    return serverKeyPrefix(provider, apiServer) + normModel;
}

inline ScreenshotRoute decideScreenshotRoute(const QString& mode,
                                             LearnedSupport learned,
                                             bool ocrAvailable)
{
    if (mode == QLatin1String("vision")) {
        return ScreenshotRoute::VisionOnly;
    }
    if (mode == QLatin1String("ocr")) {
        return ScreenshotRoute::OcrOnly;
    }

    // Auto mode:
    // - Previously confirmed unsupported -> skip vision and use local OCR directly.
    // - Unknown or confirmed supported -> try vision first, with transparent OCR fallback.
    if (learned == LearnedSupport::Unsupported) {
        return ocrAvailable ? ScreenshotRoute::OcrOnly : ScreenshotRoute::VisionOnly;
    }
    return ocrAvailable ? ScreenshotRoute::VisionWithOcrFallback : ScreenshotRoute::VisionOnly;
}

} // namespace VisionModelCapability

#endif // VISION_MODEL_CAPABILITY_H
