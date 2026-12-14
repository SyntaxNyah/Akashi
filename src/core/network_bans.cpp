#include "core/network_bans.h"

#include "akashi/logging_categories.h"
#include "shared/address.h"
#include "world/config_loading.h"

#include <QFile>

#include <algorithm>

namespace akashi {

static const QString PROVIDER_DATABASE = QStringLiteral("storage/GeoLite2-ASN.mmdb");

void NetworkBans::load(const QString &f_path)
{
    m_ranges.clear();
    const QStringList l_ranges = config::loadIpRangeBans(f_path);
    for (const QString &l_range : l_ranges) {
        const auto l_subnet = QHostAddress::parseSubnet(l_range);
        if (l_subnet.first.isNull()) {
            qCWarning(akashiConfig) << "Ignoring IP range ban that does not parse as a subnet:" << l_range;
            continue;
        }
        m_ranges.append(l_subnet);
    }
    m_providers = config::loadBannedAsns(f_path);
    if (QFile::exists(PROVIDER_DATABASE)) {
        m_provider_database.open(PROVIDER_DATABASE);
    }
    else if (!m_providers.isEmpty()) {
        qCWarning(akashiConfig) << "ipbans.json bans" << m_providers.size() << "ASNs, but storage/GeoLite2-ASN.mmdb does not exist. ASN bans are inactive.";
    }
}

bool NetworkBans::contains(const QHostAddress &f_address)
{
    QList<QHostAddress> l_addresses{f_address};
    if (const auto l_ipv4 = ipv4Inside(f_address)) {
        // Through a tunnel it is still the same network.
        l_addresses.append(*l_ipv4);
    }
    return std::any_of(l_addresses.cbegin(), l_addresses.cend(), [this](const QHostAddress &f_one) {
        if (std::any_of(m_ranges.cbegin(), m_ranges.cend(), [&f_one](const auto &f_range) { return f_one.isInSubnet(f_range.first, f_range.second); })) {
            return true;
        }
        const quint32 l_provider = m_provider_database.asnForAddress(f_one);
        return l_provider != 0 && m_providers.contains(l_provider);
    });
}

} // namespace akashi
