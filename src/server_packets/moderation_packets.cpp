#include "server_packets/moderation_packets.h"

#include "akashi/permissions.h"
#include "core/authenticator_registry.h"
#include "core/ban_store.h"
#include "core/client_identity.h"
#include "core/client_login.h"
#include "core/client_person.h"
#include "core/moderation_service.h"
#include "core/player_directory.h"
#include "core/server_settings.h"
#include "packets/packet_registry.h"
#include "protocol/ao2/moderation.h"
#include "protocol/ao2/names.h"
#include "server_packets/packet_helpers.h"

#include <functional>

namespace akashi::packets {

ModerationPackets::ModerationPackets(const ServerSettings &f_settings, const PlayerDirectory &f_players, const AuthenticatorRegistry &f_authenticators, CoreModerationService &f_moderation, const ClientLogin &f_login) :
    m_settings(f_settings),
    m_players(f_players),
    m_authenticators(f_authenticators),
    m_moderation(f_moderation),
    m_login(f_login)
{}

void ModerationPackets::registerIn(PacketRegistry &f_registry)
{
    const QString l_owner = QStringLiteral("core");
    f_registry.registerHandler({ao2::HEADER_MA, permission::user}, std::bind_front(&ModerationPackets::kickOrBan, this), l_owner);
    f_registry.registerHandler({ao2::HEADER_AUTH, permission::user}, std::bind_front(&ModerationPackets::logIn, this), l_owner);
}

void ModerationPackets::kickOrBan(const Packet &f_packet, ClientIdentity &f_identity) const
{
    const auto l_action = ao2::ModActionToServer::read(f_packet);
    if (!l_action) {
        return;
    }
    const ClientPerson &l_person = f_identity.person();
    if (!l_person.isAuthenticated()) {
        f_identity.sendServerMessage("You are not logged in!");
        return;
    }

    const bool l_is_kick = l_action->minutes == 0;
    if (l_is_kick && !f_identity.canPerform(permission::kick)) {
        f_identity.sendServerMessage("You do not have permission to kick users.");
        return;
    }
    if (!l_is_kick && !f_identity.canPerform(permission::ban)) {
        f_identity.sendServerMessage("You do not have permission to ban users.");
        return;
    }

    const ClientPerson *l_target = m_players.clientById(l_action->player_id);
    if (!l_target) {
        f_identity.sendServerMessage("User not found.");
        return;
    }
    const QString l_moderator = m_settings.authType() == AuthType::ADVANCED ? l_person.moderator_name : QStringLiteral("Moderator");
    // They may be gone after this.
    const QString l_ending = " client(s) with ipid " + l_target->ipid + " for reason: " + l_action->reason;
    if (l_is_kick) {
        f_identity.sendServerMessage("Kicked " + QString::number(m_moderation.kick(l_target->ipid, l_action->reason, l_moderator)) + l_ending);
        return;
    }

    QString l_error;
    const auto l_banned = m_moderation.findPerson(QString::number(l_action->player_id), l_error);
    if (!l_banned) {
        f_identity.sendServerMessage(l_error);
        return;
    }
    const long long l_seconds = l_action->minutes < 0 ? BanInfo::PERMANENT : l_action->minutes * 60LL;
    const auto l_result = m_moderation.banPlayers(*l_banned, l_seconds, l_action->reason, l_moderator, QStringLiteral("permanently"));
    if (!l_result.saved) {
        f_identity.sendServerMessage("The ban could not be saved, so they can come back. The server log says why.");
        return;
    }
    f_identity.sendServerMessage("Banned " + QString::number(l_result.clients_kicked) + l_ending + " (ban " + QString::number(l_result.ban_id) + ")");
}

// The packet names the system it is for, so a client never gives its password
// to one that does not run here.
void ModerationPackets::logIn(const Packet &f_packet, ClientIdentity &f_identity) const
{
    const auto l_auth = ao2::LoginToServer::read(f_packet);
    if (!l_auth) {
        return;
    }
    if (l_auth->system != m_authenticators.activeId()) {
        f_identity.sendPacket(ao2::LoginToClient{.result = QStringLiteral("0")}.write());
        f_identity.sendServerMessage("This server uses " + m_authenticators.activeId() + " authentication.");
        return;
    }
    m_login.authenticate(f_identity.person(), l_auth->values);
}

} // namespace akashi::packets
