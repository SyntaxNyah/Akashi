#pragma once

#include "akashi_core_export.h"

namespace akashi {
class ClientIdentity;
class EvidenceActions;
class Packet;
class PacketRegistry;
}

namespace akashi::packets {

// The list of evidence. An index counts in the list that this client sees, from 0.
class AKASHI_CORE_EXPORT EvidencePackets
{
  public:
    explicit EvidencePackets(EvidenceActions &f_evidence_actions);

    // It has to live as long as the packets are handled.
    void registerIn(PacketRegistry &f_registry);

  private:
    void add(const Packet &f_packet, ClientIdentity &f_identity) const;
    void edit(const Packet &f_packet, ClientIdentity &f_identity) const;
    void remove(const Packet &f_packet, ClientIdentity &f_identity) const;

    EvidenceActions &m_evidence_actions;
};

} // namespace akashi::packets
