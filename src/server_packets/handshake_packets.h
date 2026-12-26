#pragma once

#include "akashi_core_export.h"

#include <QStringList>

class ServerSettings;

namespace akashi {
class AuthenticatorRegistry;
class BanStore;
class CharacterList;
class ClientIdentity;
class CoreModerationService;
class Log;
class Packet;
class PacketRegistry;
class PairGroups;
class PlayerDirectory;
class World;
}

namespace akashi::packets {

// What a client asks before it joins: may it come in, and what is there to load.
class AKASHI_CORE_EXPORT HandshakePackets
{
  public:
    HandshakePackets(const ServerSettings &f_settings, const CharacterList &f_characters, const World &f_world, const PlayerDirectory &f_players, const BanStore &f_bans, const AuthenticatorRegistry &f_authenticators, CoreModerationService &f_moderation, const PairGroups &f_pair_groups, Log &f_log);

    // It has to live as long as the packets are handled.
    void registerIn(PacketRegistry &f_registry);

  private:
    void hello(const Packet &f_packet, ClientIdentity &f_identity) const;
    void identify(const Packet &f_packet, ClientIdentity &f_identity) const;
    void countResources(const Packet &f_packet, ClientIdentity &f_identity) const;
    void listCharacters(const Packet &f_packet, ClientIdentity &f_identity) const;
    void listMusic(const Packet &f_packet, ClientIdentity &f_identity) const;
    void keepAlive(const Packet &f_packet, ClientIdentity &f_identity) const;

    // The areas of their floor, then the songs.
    QStringList musicList(const ClientIdentity &f_identity) const;

    const ServerSettings &m_settings;
    const CharacterList &m_characters;
    const World &m_world;
    const PlayerDirectory &m_players;
    const BanStore &m_bans;
    const AuthenticatorRegistry &m_authenticators;
    CoreModerationService &m_moderation;
    const PairGroups &m_pair_groups;
    Log &m_log;
};

} // namespace akashi::packets
