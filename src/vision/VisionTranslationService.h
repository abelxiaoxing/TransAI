#ifndef VISION_TRANSLATION_SERVICE_H
#define VISION_TRANSLATION_SERVICE_H

#include <QImage>

#include "translation/StreamingChatClient.h"

// Streaming vision-chat translation: image -> multimodal LLM -> translated
// text. All networking, SSE parsing, timeouts and the thinking-params retry
// live in StreamingChatClient; this subclass only validates the request,
// encodes the image (ImagePayloadBuilder) and assembles the multimodal
// chat-completion body:
//   messages = [ system(text), user(content:[text, image_url(data-url)]) ]
// It also rewrites raw "image not supported" API errors into user guidance
// (decorateFailureMessage).
class VisionTranslationService : public StreamingChatClient
{
    Q_OBJECT
    // True when the most recent request failed cleanly (no streamed output)
    // because the server rejected image/multimodal input. Reset at the start
    // of every translateImage() call so AppView can transparently fall back
    // to OCR in auto mode without ever masking auth/network/quota failures.
    Q_PROPERTY(bool lastFailureVisionUnsupported READ lastFailureVisionUnsupported NOTIFY lastFailureVisionUnsupportedChanged)

public:
    explicit VisionTranslationService(QObject* parent = nullptr);

    bool lastFailureVisionUnsupported() const { return m_lastFailureVisionUnsupported; }

    // Explicit-parameter request API: arity/type mistakes surface at the
    // call site instead of silently missing QVariantMap keys.
    Q_INVOKABLE void translateImage(const QImage& image, const QString& targetLanguage,
                                    const QString& provider, const QString& apiServer,
                                    const QString& apiKey, const QString& model,
                                    int maxImageWidth, int jpegQuality);

    // True when an API error message indicates the endpoint/model rejected
    // image or multimodal content-array input.
    static bool isVisionUnsupportedError(const QString& errorMessage);

signals:
    void lastFailureVisionUnsupportedChanged();

protected:
    void onRequestCancelled() override;
    void onTerminalFailure(const QString& rawError, int httpStatus) override;
    QString decorateFailureMessage(const QString& error) const override;

private:
    struct VisionRequest {
        QString targetLanguage;
        QString provider;
        QString apiServer;
        QString apiKey;
        QString model;
        QByteArray imageDataUrl;
    };

    PendingRequest buildPendingRequest(const VisionRequest& request) const;
    void setLastFailureVisionUnsupported(bool unsupported);

    bool m_lastFailureVisionUnsupported = false;
    quint64 m_encodeGeneration = 0;
};

#endif // VISION_TRANSLATION_SERVICE_H
