#include "akashi/command_context.h"

#include "akashi/permissions.h"
#include "core/actions/character_actions.h"
#include "core/actions/movement_actions.h"
#include "core/actions/ooc_chat_actions.h"
#include "core/broadcaster.h"
#include "core/client_identity.h"
#include "core/client_session.h"
#include "core/command_service.h"
#include "core/moderation_service.h"
#include "core/player_directory.h"
#include "core/server_parts.h"
#include "shared/random.h"
#include "world/area.h"

#include <algorithm>

namespace akashi {

// -- TargetPlayer --

TargetPlayer::TargetPlayer(ClientIdentity *f_identity) :
    m_identity(f_identity)
{}

TargetPlayer::TargetPlayer(ClientSession *f_client) :
    TargetPlayer(f_client->active_identity)
{}

int TargetPlayer::identityId() const { return m_identity->id(); }
QString TargetPlayer::name() const { return m_identity->oocName(); }
QString TargetPlayer::character() const { return m_identity->character(); }
int TargetPlayer::areaId() const { return m_identity->areaId(); }
QString TargetPlayer::ipid() const { return m_identity->session()->ipid(); }
bool TargetPlayer::isAuthenticated() const { return m_identity->isAuthenticated(); }
bool TargetPlayer::canPerform(const QString &f_permission) const { return m_identity->canPerform(f_permission); }

void TargetPlayer::reply(const QString &f_message)
{
    m_identity->sendServerMessage(f_message);
}

bool TargetPlayer::hasSanction(const QString &f_sanction_id) const
{
    return m_identity->session()->hasSanction(f_sanction_id);
}

void TargetPlayer::setSanction(const QString &f_sanction_id, bool f_active)
{
    m_identity->session()->setSanction(f_sanction_id, f_active);
}

Refusal TargetPlayer::changeArea(int f_area_id)
{
    const Outcome l_outcome = m_identity->parts().movement_actions->changeArea(m_identity->actor(), {f_area_id});
    return l_outcome.is_done ? std::nullopt : Refusal(l_outcome.text);
}

void TargetPlayer::forceCharacterSelect()
{
    m_identity->parts().character_actions->change(m_identity->actor(), areaId(), {-1, true});
}

void TargetPlayer::sendPacket(const QString &f_header, const QStringList &f_fields)
{
    m_identity->sendPacket(Packet(f_header, f_fields));
}

void TargetPlayer::closeSocket()
{
    m_identity->session()->closeSocket();
}

QHostAddress TargetPlayer::remoteIp() const { return m_identity->session()->remoteIp(); }
QString TargetPlayer::hwid() const { return m_identity->session()->hwid(); }
QString TargetPlayer::characterName() const { return m_identity->showname(); }
bool TargetPlayer::isPmMuted() const { return m_identity->isPmMuted(); }

// -- CommandContext --

CommandContext::CommandContext(ClientIdentity *f_invoker, ServerContext *f_server, const QStringList &f_arguments,
                               const QString &f_command_name) :
    CommandCall(f_command_name, f_arguments),
    m_invoker(f_invoker),
    m_server(f_server)
{}

CommandContext::CommandContext(ClientSession *f_invoker, ServerContext *f_server, const QStringList &f_arguments,
                               const QString &f_command_name) :
    CommandContext(f_invoker->active_identity, f_server, f_arguments, f_command_name)
{}

int CommandContext::identityId() const { return m_invoker->id(); }
QString CommandContext::name() const { return m_invoker->oocName(); }
QString CommandContext::character() const { return m_invoker->character(); }
QString CommandContext::characterName() const { return m_invoker->showname(); }
int CommandContext::areaId() const { return m_invoker->areaId(); }

Area *CommandContext::area() const { return m_invoker->area(); }
QString CommandContext::areaName() const { return m_invoker->area()->name(); }
QString CommandContext::ipid() const { return m_invoker->session()->ipid(); }
QString CommandContext::hwid() const { return m_invoker->session()->hwid(); }
bool CommandContext::isAuthenticated() const { return m_invoker->isAuthenticated(); }

bool CommandContext::canPerform(const QString &f_permission) const
{
    return m_invoker->canPerform(f_permission);
}

bool CommandContext::canPerformIn(const QString &f_permission, int f_area_id) const
{
    return m_invoker->canPerformIn(f_permission, f_area_id);
}

QString CommandContext::escalatesTo() const
{
    const auto l_spec = parts().commands->spec(commandName());
    return l_spec ? l_spec->escalates_to : QString();
}

bool CommandContext::targetIsImmune(int f_target_id) const
{
    const auto l_spec = parts().commands->spec(commandName());
    if (!l_spec || l_spec->target_immune_if.isEmpty()) {
        return false;
    }
    // area.cm is the offer to *take* CM status, not the status itself:
    // walk-in areas grant it to everyone, so immunity must be read from the
    // area's live owner list rather than the permission.
    if (l_spec->target_immune_if == akashi::permission::area_cm) {
        akashi::Area *l_area = area();
        return l_area && l_area->owners().contains(f_target_id);
    }
    const ClientIdentity *l_target = parts().players->identityById(f_target_id);
    return l_target && l_target->canPerform(l_spec->target_immune_if);
}

QString CommandContext::aclRoleId() const { return m_invoker->session()->aclRoleId(); }
void CommandContext::setAclRoleId(const QString &f_role_id) { m_invoker->session()->setAclRoleId(f_role_id); }
QString CommandContext::moderatorName() const { return m_invoker->session()->moderatorName(); }
void CommandContext::setModeratorName(const QString &f_name) { m_invoker->session()->setModeratorName(f_name); }
void CommandContext::setAuthenticated(bool f_state) { m_invoker->session()->setAuthenticated(f_state); }
void CommandContext::setInLoginPrompt(bool f_state) { m_invoker->session()->setInLoginPrompt(f_state); }

void CommandContext::reply(const QString &f_message)
{
    m_invoker->sendServerMessage(f_message);
}

void CommandContext::replyToArea(const QString &f_message)
{
    parts().broadcaster->toArea(serverMessage(*parts().settings, f_message), areaId());
}

void CommandContext::replyToServer(const QString &f_message)
{
    parts().broadcaster->toAll(serverMessage(*parts().settings, f_message));
}

void CommandContext::sendPacket(const QString &f_header, const QStringList &f_fields)
{
    m_invoker->sendPacket(Packet(f_header, f_fields));
}

std::optional<Person> CommandContext::findPerson(const QString &f_text, QString &f_error) const
{
    const QStringList l_moderators{permission::see_ipids, permission::kick, permission::ban, permission::sanction_mute};
    if (std::any_of(l_moderators.begin(), l_moderators.end(), [this](const QString &f_permission) { return canPerform(f_permission); })) {
        return parts().moderation->findPerson(f_text, f_error);
    }
    bool l_is_number = false;
    const int l_id = f_text.toInt(&l_is_number);
    if (!l_is_number) {
        f_error = QStringLiteral("That does not look like a valid ID.");
        return std::nullopt;
    }
    if (!parts().players->identityById(l_id)) {
        f_error = QStringLiteral("No client with ID %1 found.").arg(f_text);
        return std::nullopt;
    }
    return parts().moderation->findPerson(f_text, f_error);
}

std::optional<TargetPlayer> CommandContext::onlineClient(const Person &f_person)
{
    if (ClientIdentity *l_identity = f_person.client_id >= 0 ? parts().players->identityById(f_person.client_id) : nullptr) {
        return TargetPlayer(l_identity);
    }
    const QList<ClientSession *> l_clients = parts().players->clientsOfPerson(f_person.ipid, f_person.hwid);
    if (l_clients.size() == 1) {
        return TargetPlayer(l_clients.first()->active_identity);
    }
    if (l_clients.isEmpty()) {
        reply(f_person.name + " is not here.");
        return std::nullopt;
    }
    QStringList l_ids;
    for (const ClientSession *l_client : l_clients) {
        l_ids.append(QString::number(l_client->sessionId()));
    }
    reply(f_person.name + " has several clients here. Use one of these IDs: " + l_ids.join(", ") + ".");
    return std::nullopt;
}

std::optional<TargetPlayer> CommandContext::player(const QString &f_argument)
{
    return onlineClient(value(f_argument).value<Person>());
}

std::optional<TargetPlayer> CommandContext::resolveTarget(int f_argument_index)
{
    QString l_error;
    const std::optional<Person> l_person = findPerson(argument(f_argument_index), l_error);
    if (!l_person) {
        reply(l_error);
        return std::nullopt;
    }
    return onlineClient(*l_person);
}

int CommandContext::genRand(int f_min, int f_max)
{
    return randomInt(f_min, f_max);
}

akashi::ServiceRegistry *CommandContext::services() const
{
    return parts().services;
}

const ServerParts &CommandContext::parts() const { return m_invoker->parts(); }

ServerContext *CommandContext::server() const
{
    return m_server;
}

} // namespace akashi
