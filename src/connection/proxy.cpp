#include "connection/proxy.h"

#include <QNetworkRequest>

namespace akashi {

TrustedProxyList parseTrustedProxies(const QString &f_text, QStringList *f_invalid)
{
    TrustedProxyList l_proxies;
    const QStringList l_entries = f_text.split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (const QString &l_entry : l_entries) {
        const QString l_name = l_entry.trimmed();
        if (l_name.isEmpty()) {
            continue;
        }
        const std::pair<QHostAddress, int> l_network = QHostAddress::parseSubnet(l_name);
        if (!l_network.first.isNull()) {
            l_proxies.append(l_network);
        }
        else if (f_invalid) {
            f_invalid->append(l_name);
        }
    }
    return l_proxies;
}

bool isTrustedProxy(const QHostAddress &f_peer, const TrustedProxyList &f_trusted)
{
    if (f_peer.isLoopback() || f_peer == QHostAddress(QStringLiteral("::ffff:127.0.0.1"))) {
        return true;
    }
    for (const auto &[l_address, l_prefix] : f_trusted) {
        if (f_peer.isInSubnet(l_address, l_prefix)) {
            return true;
        }
    }
    return false;
}

QHostAddress realAddress(const QHostAddress &f_peer, const QNetworkRequest &f_request, const TrustedProxyList &f_trusted)
{
    if (!isTrustedProxy(f_peer, f_trusted)) {
        return f_peer;
    }
    const QHostAddress l_real(QString::fromUtf8(f_request.rawHeader("x-real-ip")).trimmed());
    if (!l_real.isNull()) {
        return l_real;
    }
    const QString l_forwarded = QString::fromUtf8(f_request.rawHeader("x-forwarded-for"));
    const QStringList l_hops = l_forwarded.split(QLatin1Char(','), Qt::SkipEmptyParts);
    if (!l_hops.isEmpty()) {
        const QHostAddress l_client(l_hops.last().trimmed());
        if (!l_client.isNull()) {
            return l_client;
        }
    }
    return f_peer;
}

} // namespace akashi
