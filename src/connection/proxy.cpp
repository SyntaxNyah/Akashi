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

static const QByteArray FORWARDED_FOR = QByteArrayLiteral("x-forwarded-for");
static const QByteArray REAL_IP = QByteArrayLiteral("x-real-ip");

// A server that listens for both kinds sees an IPv4 address as ::ffff:1.2.3.4,
// which is in no IPv4 network.
static QHostAddress asIpv4(const QHostAddress &f_address)
{
    bool l_is_ipv4 = false;
    const quint32 l_ipv4 = f_address.toIPv4Address(&l_is_ipv4);
    return l_is_ipv4 ? QHostAddress(l_ipv4) : f_address;
}

bool isTrustedProxy(const QHostAddress &f_peer, const TrustedProxyList &f_trusted)
{
    const QHostAddress l_peer = asIpv4(f_peer);
    if (l_peer.isLoopback()) {
        return true;
    }
    for (const auto &[l_address, l_prefix] : f_trusted) {
        if (l_peer.isInSubnet(l_address, l_prefix)) {
            return true;
        }
    }
    return false;
}

QHostAddress realAddress(const QHostAddress &f_peer, const QNetworkRequest &f_request, const TrustedProxyList &f_trusted, const QByteArray &f_header)
{
    const QHostAddress l_peer = asIpv4(f_peer);
    if (!isTrustedProxy(l_peer, f_trusted)) {
        return l_peer;
    }
    QByteArray l_header = f_header;
    if (l_header.isEmpty()) {
        l_header = f_request.hasRawHeader(FORWARDED_FOR) ? FORWARDED_FOR : REAL_IP;
    }
    const QStringList l_hops = QString::fromUtf8(f_request.rawHeader(l_header)).split(QLatin1Char(','), Qt::SkipEmptyParts);
    QHostAddress l_found = l_peer;
    for (auto l_hop = l_hops.crbegin(); l_hop != l_hops.crend(); ++l_hop) {
        const QHostAddress l_address = asIpv4(QHostAddress(l_hop->trimmed()));
        if (l_address.isNull()) {
            break;
        }
        l_found = l_address;
        if (!isTrustedProxy(l_address, f_trusted)) {
            break;
        }
    }
    return l_found;
}

bool isProxyHeaderUnsure(const QHostAddress &f_peer, const QNetworkRequest &f_request, const TrustedProxyList &f_trusted, const QByteArray &f_header)
{
    return f_header.isEmpty() && isTrustedProxy(f_peer, f_trusted) && !f_request.hasRawHeader(FORWARDED_FOR) && f_request.hasRawHeader(REAL_IP);
}

} // namespace akashi
