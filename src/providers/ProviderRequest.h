#ifndef PROVIDER_REQUEST_H
#define PROVIDER_REQUEST_H

#include <QNetworkRequest>

#include "providers/ProviderDefaults.h"

namespace ProviderRequest {
inline QNetworkRequest json(const QUrl& url, const QString& provider, const QString& apiKey)
{
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    if (!ProviderDefaults::isOllamaProvider(provider)) {
        // Qt can copy raw headers (and the upload body) to a redirected
        // request. A bearer credential must never leave its chosen origin.
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::SameOriginRedirectPolicy);
        request.setRawHeader("Authorization", "Bearer " + apiKey.trimmed().toUtf8());
    }
    return request;
}
} // namespace ProviderRequest

#endif // PROVIDER_REQUEST_H
