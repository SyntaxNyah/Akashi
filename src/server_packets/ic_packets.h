#pragma once

#include "akashi_core_export.h"

namespace akashi {
class ClientIdentity;
class IcChatActions;
class Packet;
class PacketRegistry;
}

namespace akashi::packets {

// What characters say.
class AKASHI_CORE_EXPORT IcPackets
{
  public:
    explicit IcPackets(IcChatActions &f_ic_chat_actions);

    // It has to live as long as the packets are handled.
    void registerIn(PacketRegistry &f_registry);

  private:
    void say(const Packet &f_packet, ClientIdentity &f_identity) const;
    void keepExtras(const Packet &f_packet, ClientIdentity &f_identity) const;

    IcChatActions &m_ic_chat_actions;
};

} // namespace akashi::packets
