#include "server_packets/judge_packets.h"

#include "akashi/permissions.h"
#include "core/actions/judge_actions.h"
#include "core/client_identity.h"
#include "packets/packet_registry.h"
#include "protocol/ao2/judge.h"
#include "protocol/ao2/names.h"
#include "server_packets/packet_helpers.h"

#include <functional>

namespace akashi::packets {

JudgePackets::JudgePackets(JudgeActions &f_judge_actions) :
    m_judge_actions(f_judge_actions)
{}

void JudgePackets::registerIn(PacketRegistry &f_registry)
{
    const QString l_owner = QStringLiteral("core");
    f_registry.registerHandler({ao2::HEADER_RT, permission::user}, std::bind_front(&JudgePackets::showSplash, this), l_owner);
    f_registry.registerHandler({ao2::HEADER_HP, permission::user}, std::bind_front(&JudgePackets::changePenalty, this), l_owner);
}

void JudgePackets::showSplash(const Packet &f_packet, ClientIdentity &f_identity) const
{
    if (const auto l_splash = ao2::SplashToServer::read(f_packet)) {
        replyWith(f_identity, m_judge_actions.showSplash(f_identity.actor(), f_identity.areaId(), {l_splash->splash, l_splash->variant.value_or(QString())}));
    }
}

void JudgePackets::changePenalty(const Packet &f_packet, ClientIdentity &f_identity) const
{
    if (const auto l_penalty = ao2::PenaltyToServer::read(f_packet)) {
        replyWith(f_identity, m_judge_actions.changePenalty(f_identity.actor(), f_identity.areaId(), {l_penalty->bar, l_penalty->value}));
    }
}

} // namespace akashi::packets
