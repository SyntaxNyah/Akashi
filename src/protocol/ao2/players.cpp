#include "protocol/ao2/players.h"

#include "ao2/values.h"

namespace ao2 {

std::optional<CharacterToServer> CharacterToServer::read(const akashi::Packet &f_packet)
{
    if (f_packet.fieldCount() < 3) {
        return std::nullopt;
    }
    CharacterToServer l_packet;
    l_packet.player_id = number(f_packet, 0, -1);
    l_packet.character = number(f_packet, 1, -1);
    l_packet.hardware_id = f_packet.field(2);
    return l_packet;
}

akashi::Packet CharacterToServer::write() const
{
    return akashi::Packet(QLatin1String(HEADER_CC), {QString::number(player_id), QString::number(character), hardware_id});
}

std::optional<CharacterToClient> CharacterToClient::read(const akashi::Packet &f_packet)
{
    if (f_packet.fieldCount() < 3) {
        return std::nullopt;
    }
    CharacterToClient l_packet;
    l_packet.player_id = number(f_packet, 0, -1);
    l_packet.character = number(f_packet, 2, -1);
    return l_packet;
}

akashi::Packet CharacterToClient::write() const
{
    return akashi::Packet(QLatin1String(HEADER_PV), {QString::number(player_id), QStringLiteral("CID"), QString::number(character)});
}

std::optional<CharacterPasswordToServer> CharacterPasswordToServer::read(const akashi::Packet &f_packet)
{
    if (f_packet.fieldCount() < 1) {
        return std::nullopt;
    }
    CharacterPasswordToServer l_packet;
    l_packet.password = f_packet.field(0);
    return l_packet;
}

akashi::Packet CharacterPasswordToServer::write() const
{
    return akashi::Packet(QLatin1String(HEADER_PW), {password});
}

std::optional<CharactersTakenToClient> CharactersTakenToClient::read(const akashi::Packet &f_packet)
{
    CharactersTakenToClient l_packet;
    for (const QString &l_value : f_packet.fields()) {
        l_packet.taken.append(l_value == QStringLiteral("-1"));
    }
    return l_packet;
}

akashi::Packet CharactersTakenToClient::write() const
{
    QStringList l_fields;
    for (const bool l_taken : taken) {
        l_fields.append(l_taken ? QStringLiteral("-1") : QStringLiteral("0"));
    }
    return akashi::Packet(QLatin1String(HEADER_CHARSCHECK), l_fields);
}

std::optional<PlayerListToClient> PlayerListToClient::read(const akashi::Packet &f_packet)
{
    if (f_packet.fieldCount() < 2) {
        return std::nullopt;
    }
    PlayerListToClient l_packet;
    l_packet.player_id = number(f_packet, 0, -1);
    l_packet.update = number(f_packet, 1, PLAYER_LIST_ADD);
    return l_packet;
}

akashi::Packet PlayerListToClient::write() const
{
    return akashi::Packet(QLatin1String(HEADER_PR), {QString::number(player_id), QString::number(update)});
}

std::optional<PlayerDataToClient> PlayerDataToClient::read(const akashi::Packet &f_packet)
{
    if (f_packet.fieldCount() < 3) {
        return std::nullopt;
    }
    PlayerDataToClient l_packet;
    l_packet.player_id = number(f_packet, 0, -1);
    l_packet.type = number(f_packet, 1, PLAYER_DATA_NAME);
    l_packet.value = f_packet.field(2);
    return l_packet;
}

akashi::Packet PlayerDataToClient::write() const
{
    return akashi::Packet(QLatin1String(HEADER_PU), {QString::number(player_id), QString::number(type), value});
}

std::optional<AddPlayerToServer> AddPlayerToServer::read(const akashi::Packet &)
{
    return AddPlayerToServer{};
}

akashi::Packet AddPlayerToServer::write() const
{
    return akashi::Packet(QLatin1String(HEADER_AP));
}

std::optional<AddPlayerToClient> AddPlayerToClient::read(const akashi::Packet &f_packet)
{
    if (f_packet.fieldCount() < 1) {
        return std::nullopt;
    }
    AddPlayerToClient l_packet;
    l_packet.player_id = number(f_packet, 0, -1);
    l_packet.refusal = f_packet.field(1);
    return l_packet;
}

akashi::Packet AddPlayerToClient::write() const
{
    QStringList l_fields = {QString::number(player_id)};
    if (player_id < 0) {
        l_fields.append(refusal);
    }
    return akashi::Packet(QLatin1String(HEADER_AP), l_fields);
}

std::optional<RemovePlayerToServer> RemovePlayerToServer::read(const akashi::Packet &)
{
    return RemovePlayerToServer{};
}

akashi::Packet RemovePlayerToServer::write() const
{
    return akashi::Packet(QLatin1String(HEADER_RP));
}

} // namespace ao2
