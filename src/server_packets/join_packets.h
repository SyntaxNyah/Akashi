#pragma once

#include "akashi_core_export.h"

class PlayerList;
class ServerSettings;

namespace akashi {
class AreaRules;
class ArupBroadcaster;
class Broadcaster;
class CharacterActions;
class CharacterList;
class ClientIdentity;
class MovementActions;
class Packet;
class PacketRegistry;
class PlayerDirectory;
class World;
}

namespace akashi::packets {

// Joining the game, and playing more than one player over a connection.
class AKASHI_CORE_EXPORT JoinPackets
{
  public:
    JoinPackets(const ServerSettings &f_settings, const CharacterList &f_characters, const World &f_world, PlayerDirectory &f_players, const AreaRules &f_area_rules, const Broadcaster &f_broadcaster, ArupBroadcaster &f_area_updates, PlayerList &f_player_list, const MovementActions &f_movement_actions, CharacterActions &f_character_actions);

    // It has to live as long as the packets are handled.
    void registerIn(PacketRegistry &f_registry);

  private:
    void join(const Packet &f_packet, ClientIdentity &f_identity) const;
    void selectCharacter(const Packet &f_packet, ClientIdentity &f_identity) const;
    void addPlayer(const Packet &f_packet, ClientIdentity &f_identity) const;
    void removePlayer(const Packet &f_packet, ClientIdentity &f_identity) const;

    // Shows a new player the game, up to the end of the loading screen.
    void showGame(ClientIdentity &f_identity) const;
    void enter(ClientIdentity &f_identity) const;

    const ServerSettings &m_settings;
    const CharacterList &m_characters;
    const World &m_world;
    PlayerDirectory &m_players;
    const AreaRules &m_area_rules;
    const Broadcaster &m_broadcaster;
    ArupBroadcaster &m_area_updates;
    PlayerList &m_player_list;
    const MovementActions &m_movement_actions;
    CharacterActions &m_character_actions;
};

} // namespace akashi::packets
