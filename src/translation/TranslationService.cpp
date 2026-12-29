#include "translation/TranslationService.h"

#include "providers/ProviderDefaults.h"
#include "providers/ThinkingPolicy.h"
#include "translation/PromptBuilder.h"

TranslationService::TranslationService(QObject* parent)
    : StreamingChatClient(parent)
{
}

void TranslationService::translate(const QString& text, const QString& targetLanguage,
                                   const QString& provider, const QString& apiServer,
                                   const QString& apiKey, const QString& model)
{
    TranslationRequest request;
    request.text = text;
    request.targetLanguage = targetLanguage;
    request.provider = provider;
    request.apiServer = apiServer;
    request.apiKey = apiKey;
    request.model = model;
    translate(request);
}

void TranslationService::translate(const TranslationRequest& request)
{
    TranslationRequest normalizedRequest = request;
    normalizedRequest.provider = ProviderDefaults::normalizedProviderName(normalizedRequest.provider);

    if (normalizedRequest.apiServer.trimmed().isEmpty()) {
        normalizedRequest.apiServer = ProviderDefaults::defaultApiServerForProvider(normalizedRequest.provider);
    }

    if (normalizedRequest.text.trimmed().isEmpty()) {
        failValidation(QStringLiteral("Please enter text to translate"));
        return;
    }

    if (normalizedRequest.model.trimmed().isEmpty()) {
        failValidation(QStringLiteral("Please select a model"));
        return;
    }

    if (!ProviderDefaults::isOllamaProvider(normalizedRequest.provider) && !ProviderDefaults::isPlausibleApiKey(normalizedRequest.apiKey)) {
        failValidation(ProviderDefaults::apiKeyErrorMessage());
        return;
    }

    startRequest(buildPendingRequest(normalizedRequest));
}

TranslationService::PendingRequest TranslationService::buildPendingRequest(const TranslationRequest& request) const
{
    const auto policy = ThinkingPolicyBuilder::build(request.provider, request.apiServer, request.model);
    return chatRequest(request.provider, request.apiServer, request.apiKey, request.model,
                       PromptBuilder::buildMessages(request, policy), policy.bodyParams);
}
