#include "protocol/ao2/handshake.h"

#include "ao2/values.h"
#include "protocol/ao2/names.h"

namespace ao2 {

std::optional<DecryptorToClient> DecryptorToClient::read(const akashi::Packet &f_packet)
{
    if (f_packet.fieldCount() < 1) {
        return std::nullopt;
    }
    DecryptorToClient l_packet;
    l_packet.key = f_packet.field(0);
    return l_packet;
}

akashi::Packet DecryptorToClient::write() const
{
    return akashi::Packet(QLatin1String(HEADER_DECRYPTOR), {key});
}

std::optional<HardwareToServer> HardwareToServer::read(const akashi::Packet &f_packet)
{
    if (f_packet.fieldCount() < 1) {
        return std::nullopt;
    }
    HardwareToServer l_packet;
    l_packet.hardware_id = f_packet.field(0);
    return l_packet;
}

akashi::Packet HardwareToServer::write() const
{
    return akashi::Packet(QLatin1String(HEADER_HI), {hardware_id});
}

std::optional<SoftwareToServer> SoftwareToServer::read(const akashi::Packet &f_packet)
{
    if (f_packet.fieldCount() < 2) {
        return std::nullopt;
    }
    SoftwareToServer l_packet;
    l_packet.name = f_packet.field(0);
    l_packet.version = f_packet.field(1);
    return l_packet;
}

akashi::Packet SoftwareToServer::write() const
{
    return akashi::Packet(QLatin1String(HEADER_ID), {name, version});
}

std::optional<SoftwareToClient> SoftwareToClient::read(const akashi::Packet &f_packet)
{
    if (f_packet.fieldCount() < 3) {
        return std::nullopt;
    }
    SoftwareToClient l_packet;
    l_packet.player_id = number(f_packet, 0, -1);
    l_packet.name = f_packet.field(1);
    l_packet.version = f_packet.field(2);
    return l_packet;
}

akashi::Packet SoftwareToClient::write() const
{
    return akashi::Packet(QLatin1String(HEADER_ID), {QString::number(player_id), name, version});
}

std::optional<PlayerCountToClient> PlayerCountToClient::read(const akashi::Packet &f_packet)
{
    if (f_packet.fieldCount() < 2) {
        return std::nullopt;
    }
    PlayerCountToClient l_packet;
    l_packet.players = number(f_packet, 0, 0);
    l_packet.max_players = number(f_packet, 1, 0);
    if (f_packet.fieldCount() > 2) {
        l_packet.description = f_packet.field(2);
    }
    return l_packet;
}

akashi::Packet PlayerCountToClient::write() const
{
    QStringList l_fields = {QString::number(players), QString::number(max_players)};
    if (description) {
        l_fields.append(*description);
    }
    return akashi::Packet(QLatin1String(HEADER_PN), l_fields);
}

std::optional<FeaturesToClient> FeaturesToClient::read(const akashi::Packet &f_packet)
{
    FeaturesToClient l_packet;
    l_packet.names = f_packet.fields();
    return l_packet;
}

akashi::Packet FeaturesToClient::write() const
{
    return akashi::Packet(QLatin1String(HEADER_FL), names);
}

std::optional<AssetUrlToClient> AssetUrlToClient::read(const akashi::Packet &f_packet)
{
    if (f_packet.fieldCount() < 1) {
        return std::nullopt;
    }
    AssetUrlToClient l_packet;
    l_packet.url = f_packet.field(0);
    return l_packet;
}

akashi::Packet AssetUrlToClient::write() const
{
    return akashi::Packet(QLatin1String(HEADER_ASS), {url});
}

std::optional<ResourceCountToServer> ResourceCountToServer::read(const akashi::Packet &f_packet)
{
    Q_UNUSED(f_packet)
    return ResourceCountToServer{};
}

akashi::Packet ResourceCountToServer::write() const
{
    return akashi::Packet(QLatin1String(HEADER_ASKCHAA));
}

std::optional<ResourceCountToClient> ResourceCountToClient::read(const akashi::Packet &f_packet)
{
    if (f_packet.fieldCount() < 3) {
        return std::nullopt;
    }
    ResourceCountToClient l_packet;
    l_packet.characters = number(f_packet, 0, 0);
    l_packet.evidence = number(f_packet, 1, 0);
    l_packet.music = number(f_packet, 2, 0);
    return l_packet;
}

akashi::Packet ResourceCountToClient::write() const
{
    return akashi::Packet(QLatin1String(HEADER_SI), {QString::number(characters), QString::number(evidence), QString::number(music)});
}

std::optional<CharacterListToServer> CharacterListToServer::read(const akashi::Packet &f_packet)
{
    Q_UNUSED(f_packet)
    return CharacterListToServer{};
}

akashi::Packet CharacterListToServer::write() const
{
    return akashi::Packet(QLatin1String(HEADER_RC));
}

std::optional<CharacterListToClient> CharacterListToClient::read(const akashi::Packet &f_packet)
{
    CharacterListToClient l_packet;
    l_packet.names = f_packet.fields();
    return l_packet;
}

akashi::Packet CharacterListToClient::write() const
{
    return akashi::Packet(QLatin1String(HEADER_SC), names);
}

std::optional<MusicListToServer> MusicListToServer::read(const akashi::Packet &f_packet)
{
    Q_UNUSED(f_packet)
    return MusicListToServer{};
}

akashi::Packet MusicListToServer::write() const
{
    return akashi::Packet(QLatin1String(HEADER_RM));
}

std::optional<MusicListToClient> MusicListToClient::read(const akashi::Packet &f_packet)
{
    MusicListToClient l_packet;
    l_packet.entries = f_packet.fields();
    return l_packet;
}

akashi::Packet MusicListToClient::write() const
{
    return akashi::Packet(QLatin1String(HEADER_SM), entries);
}

std::optional<JoinToServer> JoinToServer::read(const akashi::Packet &f_packet)
{
    Q_UNUSED(f_packet)
    return JoinToServer{};
}

akashi::Packet JoinToServer::write() const
{
    return akashi::Packet(QLatin1String(HEADER_RD));
}

std::optional<JoinToClient> JoinToClient::read(const akashi::Packet &f_packet)
{
    Q_UNUSED(f_packet)
    return JoinToClient{};
}

akashi::Packet JoinToClient::write() const
{
    return akashi::Packet(QLatin1String(HEADER_DONE));
}

std::optional<KeepaliveToServer> KeepaliveToServer::read(const akashi::Packet &f_packet)
{
    if (f_packet.fieldCount() < 1) {
        return std::nullopt;
    }
    KeepaliveToServer l_packet;
    l_packet.character = number(f_packet, 0, -1);
    return l_packet;
}

akashi::Packet KeepaliveToServer::write() const
{
    return akashi::Packet(QLatin1String(HEADER_CH), {QString::number(character)});
}

std::optional<KeepaliveToClient> KeepaliveToClient::read(const akashi::Packet &f_packet)
{
    Q_UNUSED(f_packet)
    return KeepaliveToClient{};
}

akashi::Packet KeepaliveToClient::write() const
{
    return akashi::Packet(QLatin1String(HEADER_CHECK));
}

} // namespace ao2
