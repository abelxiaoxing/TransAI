#ifndef SHARED_NETWORK_ACCESS_MANAGER_H
#define SHARED_NETWORK_ACCESS_MANAGER_H

#include <QNetworkAccessManager>
#include <QUrl>

// Shared application-wide QNetworkAccessManager for the GUI/QML thread so
// TranslationService, VisionTranslationService and ModelDiscoveryService
// share HTTP/2 streams, Keep-Alive sockets and TLS session tickets instead of
// cold-starting a new handshake per service.
class SharedNetworkAccessManager
{
public:
    static QNetworkAccessManager* instance();

    // Opportunistically warms DNS + TCP + TLS for `url` (throttled per origin
    // so repeated calls from hotkeys/UI focus events are essentially free).
    static void preconnect(const QUrl& url);
};

#endif // SHARED_NETWORK_ACCESS_MANAGER_H
