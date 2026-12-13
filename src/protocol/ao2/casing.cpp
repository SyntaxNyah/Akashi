#include "protocol/ao2/casing.h"

#include "ao2/values.h"
#include "protocol/ao2/names.h"

namespace ao2 {

// The five roles, from the given position on.
static QList<bool> readRoles(const akashi::Packet &f_packet, int f_first)
{
    QList<bool> l_roles;
    for (int i = f_first; i < f_first + 5; i++) {
        bool l_ok = false;
        const int l_value = f_packet.field(i).toInt(&l_ok);
        if (!l_ok) {
            return {};
        }
        l_roles.append(l_value != 0);
    }
    return l_roles;
}

static QStringList writeRoles(const QList<bool> &f_roles)
{
    QStringList l_values;
    for (const bool l_role : f_roles) {
        l_values.append(flag(l_role));
    }
    return l_values;
}

std::optional<CasingToServer> CasingToServer::read(const akashi::Packet &f_packet)
{
    if (f_packet.fieldCount() < 7) {
        return std::nullopt;
    }
    CasingToServer l_packet;
    l_packet.roles = readRoles(f_packet, 2);
    return l_packet;
}

akashi::Packet CasingToServer::write() const
{
    // The first two values once were the case name and whether it is wanted.
    return akashi::Packet(QLatin1String(HEADER_SETCASE), QStringList{QString(), QString()} + writeRoles(roles));
}

std::optional<CaseToServer> CaseToServer::read(const akashi::Packet &f_packet)
{
    if (f_packet.fieldCount() < 6) {
        return std::nullopt;
    }
    CaseToServer l_packet;
    l_packet.title = f_packet.field(0);
    l_packet.roles = readRoles(f_packet, 1);
    return l_packet;
}

akashi::Packet CaseToServer::write() const
{
    return akashi::Packet(QLatin1String(HEADER_CASEA), QStringList{title} + writeRoles(roles));
}

std::optional<CaseToClient> CaseToClient::read(const akashi::Packet &f_packet)
{
    if (f_packet.fieldCount() < 6) {
        return std::nullopt;
    }
    CaseToClient l_packet;
    l_packet.message = f_packet.field(0);
    l_packet.roles = readRoles(f_packet, 1);
    return l_packet;
}

akashi::Packet CaseToClient::write() const
{
    return akashi::Packet(QLatin1String(HEADER_CASEA), QStringList{message} + writeRoles(roles) + QStringList{QStringLiteral("1")});
}

} // namespace ao2
