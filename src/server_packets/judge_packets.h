#pragma once

#include "akashi_core_export.h"

namespace akashi {
class ClientIdentity;
class JudgeActions;
class Packet;
class PacketRegistry;
}

namespace akashi::packets {

// The signals and the penalty bars of the judge.
class AKASHI_CORE_EXPORT JudgePackets
{
  public:
    explicit JudgePackets(JudgeActions &f_judge_actions);

    // It has to live as long as the packets are handled.
    void registerIn(PacketRegistry &f_registry);

  private:
    void showSplash(const Packet &f_packet, ClientIdentity &f_identity) const;
    void changePenalty(const Packet &f_packet, ClientIdentity &f_identity) const;

    JudgeActions &m_judge_actions;
};

} // namespace akashi::packets
