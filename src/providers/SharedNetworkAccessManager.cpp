#include "providers/SharedNetworkAccessManager.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QHash>
#include <QPointer>

namespace {
constexpr qint64 kPreconnectCooldownMs = 15 * 1000;

struct ThreadNetworkPool {
    QPointer<QNetworkAccessManager> manager;
    QHash<QString, qint64> lastPreconnectMs;
    QElapsedTimer clock;

    ThreadNetworkPool() { clock.start(); }

    QNetworkAccessManager* get()
    {
        if (!manager) {
            manager = new QNetworkAccessManager(QCoreApplication::instance());
        }
        return manager.data();
    }
};

ThreadNetworkPool& pool()
{
    thread_local ThreadNetworkPool instance;
    return instance;
}
} // namespace

QNetworkAccessManager* SharedNetworkAccessManager::instance()
{
    return pool().get();
}

void SharedNetworkAccessManager::preconnect(const QUrl& url)
{
    if (!url.isValid() || url.host().isEmpty()) {
        return;
    }
    const QString scheme = url.scheme().toLower();
    if (scheme != QLatin1String("https") && scheme != QLatin1String("http")) {
        return;
    }
    const int port = url.port(scheme == QLatin1String("https") ? 443 : 80);
    const QString key = scheme + QLatin1String("://") + url.host().toLower() + QLatin1Char(':') + QString::number(port);

    ThreadNetworkPool& p = pool();
    const qint64 now = p.clock.elapsed();
    const auto it = p.lastPreconnectMs.constFind(key);
    if (it != p.lastPreconnectMs.constEnd() && (now - it.value()) < kPreconnectCooldownMs) {
        return;
    }
    p.lastPreconnectMs.insert(key, now);

    QNetworkAccessManager* nam = p.get();
    if (scheme == QLatin1String("https")) {
        nam->connectToHostEncrypted(url.host(), static_cast<quint16>(port));
    } else {
        nam->connectToHost(url.host(), static_cast<quint16>(port));
    }
}
