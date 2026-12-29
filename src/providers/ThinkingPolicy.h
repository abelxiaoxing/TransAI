#ifndef THINKING_POLICY_H
#define THINKING_POLICY_H

#include <QJsonObject>
#include <QString>

// Request parameters control actual compute; the shared prompt and stream
// filter cover endpoints that cannot switch off (or silently ignore) reasoning.
struct ThinkingPolicy
{
    QJsonObject bodyParams;
    bool noThinkTag = false;
    QString promptSuffix() const;
};

class ThinkingPolicyBuilder
{
public:
    static ThinkingPolicy build(const QString& provider, const QString& apiServer, const QString& model);
    static bool isThinkingParamRejection(const QString& errorMessage, const QString& parameter);
    static QJsonObject fallback(const QJsonObject& rejected, const QString& errorMessage);
};

#endif // THINKING_POLICY_H
