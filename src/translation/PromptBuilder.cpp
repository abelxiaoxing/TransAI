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
    // Tag-style delimiters are far less likely to appear inside user text than
    // triple backticks, and are easier for the model to keep intact.
    QString systemPrompt = QString("Translate the text enclosed in <text_to_translate> tags into %1. "
                                   "Only return the translated result; do not interpret it, "
                                   "do not include the tags.").arg(targetLanguage);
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
