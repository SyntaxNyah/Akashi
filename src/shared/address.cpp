#include "shared/address.h"

#include <QtEndian>

#include <algorithm>

namespace akashi {

// Addresses that many networks use at once say nothing about the person.
static bool isShared(const QHostAddress &f_ipv4)
{
    static const QList<std::pair<QHostAddress, int>> s_networks = [] {
        QList<std::pair<QHostAddress, int>> l_networks;
        for (const char *l_network : {"0.0.0.0/8", "10.0.0.0/8", "100.64.0.0/10", "127.0.0.0/8", "169.254.0.0/16", "172.16.0.0/12", "192.168.0.0/16", "224.0.0.0/3"}) {
            l_networks.append(QHostAddress::parseSubnet(QLatin1String(l_network)));
        }
        return l_networks;
    }();
    return std::any_of(s_networks.begin(), s_networks.end(), [&](const auto &f_network) { return f_ipv4.isInSubnet(f_network.first, f_network.second); });
}

std::optional<QHostAddress> ipv4Inside(const QHostAddress &f_address)
{
    if (f_address.protocol() != QAbstractSocket::IPv6Protocol) {
        return std::nullopt;
    }
    const Q_IPV6ADDR l_bytes = f_address.toIPv6Address();
    const auto l_starts_with = [&](std::initializer_list<quint8> f_prefix) { return std::equal(f_prefix.begin(), f_prefix.end(), l_bytes.c); };
    const auto l_ipv4_at = [&](int f_position) { return QHostAddress(qFromBigEndian<quint32>(l_bytes.c + f_position)); };

    if (l_starts_with({0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xff})) {
        // The same address, only written in another way.
        return l_ipv4_at(12);
    }
    QHostAddress l_ipv4;
    if (l_starts_with({0x20, 0x02})) { // 6to4
        l_ipv4 = l_ipv4_at(2);
    }
    else if (l_starts_with({0x20, 0x01, 0, 0})) { // Teredo stores it with every bit turned around
        l_ipv4 = QHostAddress(~l_ipv4_at(12).toIPv4Address());
    }
    else if (l_starts_with({0, 0x64, 0xff, 0x9b, 0, 0, 0, 0, 0, 0, 0, 0})) { // NAT64
        l_ipv4 = l_ipv4_at(12);
    }
    return l_ipv4.isNull() || isShared(l_ipv4) ? std::nullopt : std::optional(l_ipv4);
}

QString addressOwner(const QHostAddress &f_address)
{
    if (const auto l_ipv4 = ipv4Inside(f_address)) {
        return l_ipv4->toString();
    }
    if (f_address.protocol() != QAbstractSocket::IPv6Protocol) {
        return f_address.toString();
    }
    Q_IPV6ADDR l_network = f_address.toIPv6Address();
    if (f_address.isLoopback()) {
        return f_address.toString();
    }
    std::fill(l_network.c + 8, l_network.c + 16, quint8(0));
    return QHostAddress(l_network).toString() + QStringLiteral("/64");
}

} // namespace akashi
