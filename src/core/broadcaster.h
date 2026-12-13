#pragma once

#include "akashi_core_export.h"
#include "protocol/packet.h"

namespace akashi {

class Area;
class CharacterList;
class ClientIdentity;
class PlayerDirectory;
class World;

// Sends packets to everyone, or to everyone in an area.
class AKASHI_CORE_EXPORT Broadcaster
{
  public:
    Broadcaster(World &f_world, PlayerDirectory &f_players, CharacterList &f_characters);

    void toAll(const Packet &f_packet) const;
    // Does nothing when there is no such area.
    void toArea(const Packet &f_packet, int f_area_id) const;

    // Tells everyone in the area which characters are taken.
    void takenCharacters(const Area &f_area) const;
    // What one of them is told. To somebody with a character curse,
    // everything they may not play looks taken.
    Packet takenCharactersFor(const Area &f_area, const ClientIdentity &f_identity) const;

  private:
    World &m_world;
    PlayerDirectory &m_players;
    CharacterList &m_characters;
};

} // namespace akashi
