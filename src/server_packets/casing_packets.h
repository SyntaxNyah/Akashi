#pragma once

#include "akashi_core_export.h"

namespace akashi {
class ClientIdentity;
class Packet;
class PacketRegistry;
class PlayerDirectory;
}

namespace akashi::packets {

// Who looks for a case, and who wants to hear of it.
class AKASHI_CORE_EXPORT CasingPackets
{
  public:
    explicit CasingPackets(const PlayerDirectory &f_players);

    // It has to live as long as the packets are handled.
    void registerIn(PacketRegistry &f_registry);

  private:
    void setPreferences(const Packet &f_packet, ClientIdentity &f_identity) const;
    void announceCase(const Packet &f_packet, ClientIdentity &f_identity) const;

    const PlayerDirectory &m_players;
};

} // namespace akashi::packets
