#include "translation/PromptBuilder.h"

namespace {
QString effectiveTargetLanguage(const QString& targetLanguage)
{
    const QString trimmed = targetLanguage.trimmed();
    return trimmed.isEmpty() ? QStringLiteral("English") : trimmed;
}
} // namespace

QJsonArray PromptBuilder::buildMessages(const TranslationRequest& request, const ThinkingPolicy& policy)
{
    QJsonArray messages;
    const QString targetLanguage = effectiveTargetLanguage(request.targetLanguage);
    // Keep the static instruction prefix first for provider KV-cache hits,
    // with the variable target language at the end. Tag delimiters avoid
    // colliding with backticks inside code/markdown input.
    QString systemPrompt = QStringLiteral(
        "Translate the text inside <text_to_translate> tags accurately and naturally. "
        "Output only the translation without tags or commentary. Target language: %1.").arg(targetLanguage);
    const QString userMsg = "<text_to_translate>" + request.text + "</text_to_translate>";

    systemPrompt += policy.promptSuffix();

    messages.append(createMessage("system", systemPrompt));
    messages.append(createMessage("user", userMsg));
    return messages;
}

QJsonObject PromptBuilder::createMessage(const QString& role, const QString& content)
{
    QJsonObject message;
    message.insert("role", role);
    message.insert("content", content);
    return message;
}
