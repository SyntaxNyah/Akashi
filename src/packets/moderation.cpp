#include "packets/moderation.h"

#include "akashi/permissions.h"
#include "packets/packet_registry.h"
#include "protocol/ao2/moderation.h"
#include "protocol/ao2/names.h"

#include <algorithm>

namespace akashi {

namespace {

class ModcallHandler : public PacketHandler
{
  public:
    void handle(const Packet &f_packet, PacketContext &f_context) const override
    {
        const auto l_modcall = ao2::ModcallToServer::read(f_packet);
        if (!l_modcall) {
            return;
        }

        QString l_caller = f_context.oocName();
        if (l_caller.isEmpty()) {
            l_caller = f_context.character();
        }

        QString l_notice = "!!!MODCALL!!!\nArea: " + f_context.areaName() +
                           "\nCaller: [" + QString::number(f_context.sessionId()) + "]" + l_caller + "\n";
        QString l_webhook_reason = l_modcall->reason;
        if (l_modcall->player_id != -1) {
            if (const auto l_target = f_context.playerName(l_modcall->player_id)) {
                l_notice.append("Regarding: " + *l_target + "\n");
                l_webhook_reason.append(" (Regarding: " + *l_target + ")");
            }
        }
        l_notice.append("Reason: " + l_modcall->reason);

        f_context.broadcastModerators(ao2::ModcallToClient{.message = l_notice}.write());
        f_context.recordModcall(l_webhook_reason);
    }
};

class ModActionHandler : public PacketHandler
{
  public:
    void handle(const Packet &f_packet, PacketContext &f_context) const override
    {
        const auto l_action = ao2::ModActionToServer::read(f_packet);
        if (!l_action) {
            return;
        }

        if (!f_context.isAuthenticated()) {
            f_context.sendServerMessage("You are not logged in!");
            return;
        }

        const bool l_is_kick = l_action->minutes == 0;
        if (l_is_kick && !f_context.canPerform(permission::kick)) {
            f_context.sendServerMessage("You do not have permission to kick users.");
            return;
        }
        if (!l_is_kick && !f_context.canPerform(permission::ban)) {
            f_context.sendServerMessage("You do not have permission to ban users.");
            return;
        }

        if (!f_context.playerName(l_action->player_id)) {
            f_context.sendServerMessage("User not found.");
            return;
        }

        if (l_is_kick) {
            f_context.kickPlayer(l_action->player_id, l_action->reason);
        }
        else {
            f_context.banPlayer(l_action->player_id, std::max(l_action->minutes, -1), l_action->reason);
        }
    }
};

// AUTH: a self-describing login. Field 0 must name the server's single
// active system - the honest desync error keeps a client from feeding
// its credentials to a system that is not running.
class AuthenticateHandler : public PacketHandler
{
  public:
    void handle(const Packet &f_packet, PacketContext &f_context) const override
    {
        const auto l_auth = ao2::LoginToServer::read(f_packet);
        if (!l_auth) {
            return;
        }
        if (l_auth->system != f_context.activeAuthSystemId()) {
            f_context.sendPacket(ao2::LoginToClient{.result = QStringLiteral("0")}.write());
            f_context.sendServerMessage("This server uses " + f_context.activeAuthSystemId() + " authentication.");
            return;
        }

        f_context.authenticate(l_auth->values);
    }
};

} // namespace

void registerModerationPackets(PacketRegistry &f_handlers)
{
    const QString l_owner = QStringLiteral("core");

    f_handlers.registerHandler({ao2::HEADER_ZZ, permission::user}, std::make_shared<ModcallHandler>(), l_owner);
    f_handlers.registerHandler({ao2::HEADER_MA, permission::user}, std::make_shared<ModActionHandler>(), l_owner);
    // The system id plus at least one argument; joined-only, so a pre-join
    // AUTH dies at dispatch like the rest of the family.
    f_handlers.registerHandler({ao2::HEADER_AUTH, permission::user}, std::make_shared<AuthenticateHandler>(), l_owner);
}

} // namespace akashi
