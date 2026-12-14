#pragma once

#include "akashi_core_export.h"

#include <QString>

namespace akashi {
class ClientIdentity;
class MovementActions;
class MusicActions;
class Packet;
class PacketRegistry;
class World;
}

namespace akashi::packets {

// The list that has both the areas and the songs.
class AKASHI_CORE_EXPORT MusicPackets
{
  public:
    MusicPackets(MusicActions &f_music_actions, MovementActions &f_movement_actions, const World &f_world);

    // It has to live as long as the packets are handled.
    void registerIn(PacketRegistry &f_registry);

  private:
    void pick(const Packet &f_packet, ClientIdentity &f_identity) const;

    void play(const QString &f_entry, int f_effects, ClientIdentity &f_identity) const;

    MusicActions &m_music_actions;
    MovementActions &m_movement_actions;
    const World &m_world;
};

} // namespace akashi::packets
