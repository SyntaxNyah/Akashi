#include "server_packets/ic_packets.h"

#include "akashi/permissions.h"
#include "core/actions/ic_chat_actions.h"
#include "core/client_identity.h"
#include "core/client_person.h"
#include "core/pair_groups.h"
#include "packets/packet_registry.h"
#include "protocol/ao2/ic.h"
#include "protocol/ao2/names.h"
#include "server_packets/packet_helpers.h"

#include <functional>

namespace akashi::packets {

// A longer value of a MEX is left out.
static const int LONGEST_EXTRA = 500;

IcPackets::IcPackets(IcChatActions &f_ic_chat_actions, const PairGroups &f_pair_groups) :
    m_ic_chat_actions(f_ic_chat_actions),
    m_pair_groups(f_pair_groups)
{}

void IcPackets::registerIn(PacketRegistry &f_registry)
{
    const QString l_owner = QStringLiteral("core");
    f_registry.registerHandler({ao2::HEADER_MS, permission::user}, std::bind_front(&IcPackets::say, this), l_owner);
    f_registry.registerHandler({ao2::HEADER_MEX, permission::user}, std::bind_front(&IcPackets::keepExtras, this), l_owner);
    f_registry.registerHandler({ao2::HEADER_PG, permission::user}, std::bind_front(&IcPackets::askForPairGroups, this), l_owner);
    f_registry.registerHandler({ao2::HEADER_PGP, permission::user}, std::bind_front(&IcPackets::moveInPairGroup, this), l_owner);
}

void IcPackets::say(const Packet &f_packet, ClientIdentity &f_identity) const
{
    const auto l_message = ao2::IcToServer::read(f_packet);
    // The sender can only speak as its own character.
    if (!l_message || l_message->char_id != f_identity.char_id) {
        return;
    }
    IcLine l_line(*l_message);
    const auto &l_next = f_identity.person().next_extras;
    if (l_next && l_next->player_id == f_identity.id()) {
        l_line.look = l_next->extras.look;
        l_line.text_effects = l_next->extras.text_effects;
    }
    replyWith(f_identity, m_ic_chat_actions.say(f_identity.actor(), f_identity.areaId(), l_line));
}

// ClientSession forgets them after the next packet.
void IcPackets::keepExtras(const Packet &f_packet, ClientIdentity &f_identity) const
{
    auto l_extras = ao2::MessageExtrasToServer::read(f_packet);
    if (!l_extras) {
        return;
    }
    if (l_extras->isRequest()) {
        f_identity.person().wants_message_extras = true;
        return;
    }
    for (QString *l_value : {&l_extras->look, &l_extras->text_effects}) {
        if (l_value->size() > LONGEST_EXTRA) {
            l_value->clear();
        }
    }
    f_identity.person().next_extras = {f_identity.id(), *l_extras};
}

void IcPackets::askForPairGroups(const Packet &, ClientIdentity &f_identity) const
{
    f_identity.person().wants_pair_groups = true;
    m_pair_groups.show(f_identity);
}

void IcPackets::moveInPairGroup(const Packet &f_packet, ClientIdentity &f_identity) const
{
    if (const auto l_place = ao2::PairPlaceToServer::read(f_packet)) {
        m_pair_groups.moveTo(f_identity, *l_place);
    }
}

} // namespace akashi::packets
