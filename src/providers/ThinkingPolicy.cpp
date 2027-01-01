#include "providers/ThinkingPolicy.h"

#include <QRegularExpression>
#include <QUrl>

#include "providers/ProviderDefaults.h"

namespace {
QString openAiEffort(const QString& model)
{
    // GPT-5 originally introduced minimal. 5.1+ general-purpose models
    // support none. Pro, chat aliases and Codex have different constraints.
    static const QRegularExpression oSeries(R"(^o[134](?:[-._]|$))");
    if (model.contains("-pro") || model.contains("-chat")) return {};
    if (oSeries.match(model).hasMatch() || model.startsWith("gpt-oss")) return "low";
    if (!model.startsWith("gpt-5")) return {};
    if (model.contains("codex")) return "low";
    if (model.startsWith("gpt-5.")) return "none";
    return "minimal";
}
}

QString ThinkingPolicy::promptSuffix() const
{
    QString hint = QStringLiteral(" Respond directly with the final answer only. "
                                  "Do not show any thinking, reasoning, chain-of-thought or analysis steps.");
    if (noThinkTag) hint += QStringLiteral(" /no_think");
    return hint;
}

ThinkingPolicy ThinkingPolicyBuilder::build(const QString& provider, const QString& apiServer, const QString& model)
{
    ThinkingPolicy policy;
    const QString host = QUrl(apiServer).host().toLower();
    const QString name = model.trimmed().toLower().section('/', -1).section(':', 0, 0);
    const bool qwen = name.contains("qwen3") || name.contains("qwq")
        || (name.contains("qwen") && name.contains("think"));
    const bool deepSeek = name.startsWith("deepseek");
    const bool reasoner = deepSeek && (name.contains("reasoner") || name.contains("-r1") || name.contains("-r2"));
    const bool glmThinking = name.startsWith("glm-4.5") || name.startsWith("glm-4.6")
        || name.startsWith("glm-4.7") || name.startsWith("glm-z1");
    const bool glmRequired = name.startsWith("glm-z1");
    const bool geminiThinking = name.startsWith("gemini-2.5") || name.startsWith("gemini-3");
    const bool geminiPro = geminiThinking && name.contains("pro");
    const bool doubaoThinking = name.startsWith("doubao-seed") || name.contains("doubao-1-5-thinking");
    const bool kimiThinking = name.startsWith("kimi") && name.contains("think");
    const QString effort = openAiEffort(name);
    policy.noThinkTag = qwen || reasoner;

    if (ProviderDefaults::isOllamaProvider(provider.trimmed().toLower())) {
        // We use /v1/chat/completions, NOT /api/chat. `think: false` belongs
        // to the native API and can be silently ignored on the former.
        policy.bodyParams.insert("reasoning_effort", name.startsWith("gpt-oss") ? "low" : "none");
    } else if (host == "openrouter.ai" || host.endsWith(".openrouter.ai")) {
        QString level = effort;
        if (reasoner || glmRequired || geminiPro || kimiThinking
            || name.contains("qwq") || name.contains("think") || name.contains("minimax"))
            level = "low";
        else if (qwen || deepSeek || glmThinking || geminiThinking || doubaoThinking)
            level = "none";
        if (!level.isEmpty()) policy.bodyParams.insert("reasoning", QJsonObject{{"effort", level}});
    } else if ((deepSeek && !reasoner) || (glmThinking && !glmRequired) || doubaoThinking || kimiThinking) {
        policy.bodyParams.insert("thinking", QJsonObject{{"type", "disabled"}});
    } else if (qwen) {
        policy.bodyParams.insert("enable_thinking", false);
    } else if (geminiThinking) {
        policy.bodyParams.insert("reasoning_effort", geminiPro ? "low" : "none");
    } else if (!effort.isEmpty()) {
        policy.bodyParams.insert("reasoning_effort", effort);
    }
    return policy;
}

bool ThinkingPolicyBuilder::isThinkingParamRejection(const QString& errorMessage, const QString& parameter)
{
    // Require the exact parameter we sent, not just a mention of a model
    // containing 'think' in an unrelated error (e.g. unsupported image input).
    if (parameter.isEmpty()) return false;
    const QString message = errorMessage.toLower();
    const QRegularExpression field("\\b" + QRegularExpression::escape(parameter) + "\\b");
    if (!field.match(message).hasMatch()) return false;
    static const QRegularExpression rejection(
        R"(unknown (parameter|field)|unexpected (parameter|field)|unrecognized|extra (fields|inputs) not permitted|extra_forbidden|invalid (parameter|value)|unsupported (parameter|value)|not supported|does not support|not allowed|supported values|must be one of)");
    return rejection.match(message).hasMatch();
}

QJsonObject ThinkingPolicyBuilder::fallback(const QJsonObject& rejected, const QString& errorMessage)
{
    // Don't guess another field on strict relays. A provider explicitly
    // listing accepted values lets the one retry still minimize reasoning.
    const QString message = errorMessage.toLower();
    const bool nested = rejected.contains("reasoning");
    if (!nested && !rejected.contains("reasoning_effort")) return {};
    const QString current = nested ? rejected.value("reasoning").toObject().value("effort").toString()
                                   : rejected.value("reasoning_effort").toString();
    const int options = message.indexOf(QRegularExpression("supported values|must be one of|allowed values"));
    if (options < 0) return {};
    for (const QString& level : {QStringLiteral("none"), QStringLiteral("minimal"), QStringLiteral("low")}) {
        if (current != level && message.indexOf(QRegularExpression("\\b" + level + "\\b"), options) >= 0) {
            if (nested) return {{"reasoning", QJsonObject{{"effort", level}}}};
            return {{"reasoning_effort", level}};
        }
    }
    return {};
}
