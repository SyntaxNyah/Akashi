#include "protocol/ao2/moderation.h"

#include "ao2/values.h"
#include "protocol/ao2/names.h"

namespace ao2 {

std::optional<ModcallToServer> ModcallToServer::read(const akashi::Packet &f_packet)
{
    if (f_packet.fieldCount() < 2) {
        return std::nullopt;
    }
    ModcallToServer l_packet;
    l_packet.reason = f_packet.field(0);
    l_packet.player_id = number(f_packet, 1, -1);
    return l_packet;
}

akashi::Packet ModcallToServer::write() const
{
    return akashi::Packet(QLatin1String(HEADER_ZZ), {reason, QString::number(player_id)});
}

std::optional<ModcallToClient> ModcallToClient::read(const akashi::Packet &f_packet)
{
    if (f_packet.fieldCount() < 1) {
        return std::nullopt;
    }
    ModcallToClient l_packet;
    l_packet.message = f_packet.field(0);
    return l_packet;
}

akashi::Packet ModcallToClient::write() const
{
    return akashi::Packet(QLatin1String(HEADER_ZZ), {message});
}

std::optional<ModActionToServer> ModActionToServer::read(const akashi::Packet &f_packet)
{
    if (f_packet.fieldCount() < 3) {
        return std::nullopt;
    }
    ModActionToServer l_packet;
    l_packet.player_id = number(f_packet, 0, -1);
    l_packet.minutes = number(f_packet, 1, 0);
    l_packet.reason = f_packet.field(2);
    return l_packet;
}

akashi::Packet ModActionToServer::write() const
{
    return akashi::Packet(QLatin1String(HEADER_MA), {QString::number(player_id), QString::number(minutes), reason});
}

std::optional<LoginToServer> LoginToServer::read(const akashi::Packet &f_packet)
{
    if (f_packet.fieldCount() < 2) {
        return std::nullopt;
    }
    LoginToServer l_packet;
    l_packet.system = f_packet.field(0);
    l_packet.values = f_packet.fields().mid(1);
    return l_packet;
}

akashi::Packet LoginToServer::write() const
{
    return akashi::Packet(QLatin1String(HEADER_AUTH), QStringList{system} + values);
}

std::optional<LoginToClient> LoginToClient::read(const akashi::Packet &f_packet)
{
    if (f_packet.fieldCount() < 1) {
        return std::nullopt;
    }
    LoginToClient l_packet;
    l_packet.result = f_packet.field(0);
    l_packet.values = f_packet.fields().mid(1);
    return l_packet;
}

akashi::Packet LoginToClient::write() const
{
    return akashi::Packet(QLatin1String(HEADER_AUTH), QStringList{result} + values);
}

std::optional<DisconnectToClient> DisconnectToClient::read(const akashi::Packet &f_packet)
{
    if (f_packet.fieldCount() < 1) {
        return std::nullopt;
    }
    DisconnectToClient l_packet;
    l_packet.reason = f_packet.field(0);
    return l_packet;
}

akashi::Packet DisconnectToClient::write() const
{
    return akashi::Packet(QLatin1String(HEADER_BD), {reason});
}

std::optional<KickToClient> KickToClient::read(const akashi::Packet &f_packet)
{
    if (f_packet.fieldCount() < 1) {
        return std::nullopt;
    }
    KickToClient l_packet;
    l_packet.reason = f_packet.field(0);
    return l_packet;
}

akashi::Packet KickToClient::write() const
{
    return akashi::Packet(QLatin1String(HEADER_KK), {reason});
}

std::optional<BanToClient> BanToClient::read(const akashi::Packet &f_packet)
{
    if (f_packet.fieldCount() < 1) {
        return std::nullopt;
    }
    BanToClient l_packet;
    l_packet.reason = f_packet.field(0);
    return l_packet;
}

akashi::Packet BanToClient::write() const
{
    return akashi::Packet(QLatin1String(HEADER_KB), {reason});
}

} // namespace ao2
