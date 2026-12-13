#pragma once

#include "akashi_core_export.h"
#include "protocol/packet.h"

#include <QStringList>

#include <functional>

namespace akashi {

class Area;
class CharacterList;
class ClientSession;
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

    // One finished in-character message. f_viewer_fields gives the fields one
    // player sees, without it everyone gets f_fields.
    void icToArea(const QStringList &f_fields, int f_area_id, const std::function<QStringList(ClientSession *)> &f_viewer_fields = {}) const;

    // Tells everyone in the area which characters are taken.
    void takenCharacters(const Area &f_area) const;

  private:
    World &m_world;
    PlayerDirectory &m_players;
    CharacterList &m_characters;
};

} // namespace akashi
