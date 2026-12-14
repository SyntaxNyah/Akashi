// AI-generated: written by Claude.
#pragma once

#include "akashi_core_export.h"
#include "protocol/packet.h"

#include <QList>

class ServerSettings;

namespace akashi {

class ArupBroadcaster;
class ClientIdentity;
class PlayerDirectory;
class World;

// Shows somebody what the area looks like that they come to: evidence,
// penalties, background, timers, music and the other areas of the floor.
class AKASHI_CORE_EXPORT AreaOverview
{
  public:
    AreaOverview(const World &f_world, const PlayerDirectory &f_players, const ArupBroadcaster &f_area_updates, const ServerSettings &f_settings);

    // Shows them the area that they are in. They know the areas of the floor
    // that they came from. Everybody else there gets the evidence again.
    void show(ClientIdentity &f_identity, int f_from_floor = -1) const;

  private:
    QList<Packet> packetsFor(const ClientIdentity &f_identity, int f_from_floor) const;

    const World &m_world;
    const PlayerDirectory &m_players;
    const ArupBroadcaster &m_area_updates;
    const ServerSettings &m_settings;
};

} // namespace akashi
