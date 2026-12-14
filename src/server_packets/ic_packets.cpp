#include "server_packets/ic_packets.h"

#include "akashi/permissions.h"
#include "core/actions/ic_chat_actions.h"
#include "core/client_identity.h"
#include "packets/packet_registry.h"
#include "protocol/ao2/ic.h"
#include "protocol/ao2/names.h"
#include "server_packets/packet_helpers.h"

#include <functional>

namespace akashi::packets {

IcPackets::IcPackets(IcChatActions &f_ic_chat_actions) :
    m_ic_chat_actions(f_ic_chat_actions)
{}

void IcPackets::registerIn(PacketRegistry &f_registry)
{
    const QString l_owner = QStringLiteral("core");
    f_registry.registerHandler({ao2::HEADER_MS, permission::user}, std::bind_front(&IcPackets::say, this), l_owner);
}

void IcPackets::say(const Packet &f_packet, ClientIdentity &f_identity) const
{
    const auto l_message = ao2::IcToServer::read(f_packet);
    // The sender can only speak as its own character.
    if (l_message && l_message->char_id == f_identity.char_id) {
        replyWith(f_identity, m_ic_chat_actions.say(f_identity.actor(), f_identity.areaId(), IcLine(*l_message)));
    }
}

} // namespace akashi::packets
