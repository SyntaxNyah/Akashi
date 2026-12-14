#include "server_packets/evidence_packets.h"

#include "akashi/permissions.h"
#include "core/actions.h"
#include "core/actions/evidence_actions.h"
#include "core/client_identity.h"
#include "packets/packet_registry.h"
#include "protocol/ao2/evidence.h"
#include "protocol/ao2/names.h"
#include "server_packets/packet_helpers.h"
#include "world/area.h"

#include <functional>

namespace akashi::packets {

EvidencePackets::EvidencePackets(EvidenceActions &f_evidence_actions) :
    m_evidence_actions(f_evidence_actions)
{}

void EvidencePackets::registerIn(PacketRegistry &f_registry)
{
    const QString l_owner = QStringLiteral("core");
    f_registry.registerHandler({ao2::HEADER_PE, permission::user}, std::bind_front(&EvidencePackets::add, this), l_owner);
    f_registry.registerHandler({ao2::HEADER_EE, permission::user}, std::bind_front(&EvidencePackets::edit, this), l_owner);
    f_registry.registerHandler({ao2::HEADER_DE, permission::user}, std::bind_front(&EvidencePackets::remove, this), l_owner);
}

// After a change of something that was there already.
static void answer(ClientIdentity &f_identity, const Outcome &f_outcome)
{
    replyWith(f_identity, f_outcome);
    // The client may have an old list, or show the change already.
    if (!f_outcome.is_done) {
        f_identity.sendPacket(evidenceList(*f_identity.area(), f_identity));
    }
}

void EvidencePackets::add(const Packet &f_packet, ClientIdentity &f_identity) const
{
    if (const auto l_add = ao2::EvidenceAddToServer::read(f_packet)) {
        replyWith(f_identity, m_evidence_actions.add(f_identity.actor(), f_identity.areaId(), {l_add->evidence.name, l_add->evidence.description, l_add->evidence.image}));
    }
}

void EvidencePackets::edit(const Packet &f_packet, ClientIdentity &f_identity) const
{
    if (const auto l_edit = ao2::EvidenceEditToServer::read(f_packet)) {
        answer(f_identity, m_evidence_actions.edit(f_identity.actor(), f_identity.areaId(), {l_edit->index + 1, l_edit->evidence.name, l_edit->evidence.description, l_edit->evidence.image}));
    }
}

void EvidencePackets::remove(const Packet &f_packet, ClientIdentity &f_identity) const
{
    if (const auto l_delete = ao2::EvidenceDeleteToServer::read(f_packet)) {
        answer(f_identity, m_evidence_actions.remove(f_identity.actor(), f_identity.areaId(), {l_delete->index + 1}));
    }
}

} // namespace akashi::packets
