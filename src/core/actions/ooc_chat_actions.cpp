#include "core/actions/ooc_chat_actions.h"

#include "akashi/event.h"
#include "akashi/log_event.h"
#include "akashi/permissions.h"
#include "core/client_identity.h"
#include "core/client_person.h"
#include "core/player_directory.h"
#include "core/server_settings.h"
#include "protocol/ao2/chat.h"
#include "world/area.h"
#include "world/world.h"

namespace akashi {

using ooc::Channel;

// One action for plugins, but the area rules only know what is said in an area.
// These are functions because the names of the events are not there yet when
// the variables of a file are set up.
static const ActionKind &sayInAreaKind()
{
    static const ActionKind s_kind{.name = QStringLiteral("say_ooc"), .rule = OocMessageEvent::id};
    return s_kind;
}
static const ActionKind &sayElsewhereKind()
{
    static const ActionKind s_kind{.name = QStringLiteral("say_ooc"), .rule = GlobalMessageEvent::id, .tells_ipid = true};
    return s_kind;
}
static const ActionKind &sayToModeratorsKind()
{
    static const ActionKind s_kind{.name = QStringLiteral("say_ooc")};
    return s_kind;
}

static const ActionKind &kindOf(Channel f_channel)
{
    switch (f_channel) {
    case Channel::Area:
        return sayInAreaKind();
    case Channel::Moderators:
    case Channel::GlobalModerator:
    case Channel::AreaModerator:
        return sayToModeratorsKind();
    default:
        return sayElsewhereKind();
    }
}

Packet serverMessage(const ServerSettings &f_settings, const QString &f_text)
{
    return ao2::ChatToClient{.name = f_settings.nickname(), .message = f_text, .from_server = true}.write();
}

OocChatActions::OocChatActions(Actions &f_actions, const World &f_world, const PlayerDirectory &f_players, const ServerSettings &f_settings) :
    m_actions(f_actions),
    m_world(f_world),
    m_players(f_players),
    m_settings(f_settings)
{
    m_actions.add<OocMessage>(sayInAreaKind(), std::bind_front(&OocChatActions::say, this));
}

Refusal OocChatActions::mayTalk(const ClientIdentity &f_identity, int f_area_id, Channel f_channel) const
{
    // A muted moderator keeps the commands.
    const bool l_is_staff = f_channel != Channel::Area && f_identity.person().isAuthenticated();
    if (!l_is_staff && !f_identity.canPerform(permission::ooc_chat)) {
        return "You are OOC muted, and cannot speak.";
    }
    if (f_channel == Channel::Cm && !m_world.areaById(f_area_id)->owners().contains(f_identity.id())) {
        return "You are not CM in that area.";
    }
    return std::nullopt;
}

// Nothing means everyone in the area. It is asked after the plugins, so it reads
// the message and not a copy.
ActionReceivers OocChatActions::receivers(const Actor &f_actor, const OocMessage &f_message) const
{
    switch (f_message.channel) {
    case Channel::Global:
        return [](const ClientIdentity &f_identity) { return f_identity.person().is_global_enabled; };
    case Channel::Advert:
        return [](const ClientIdentity &f_identity) { return f_identity.person().is_advert_enabled; };
    case Channel::Pm:
        return [&f_message](const ClientIdentity &f_identity) { return f_identity.id() == f_message.to; };
    case Channel::Moderators:
    case Channel::GlobalModerator:
        return [](const ClientIdentity &f_identity) { return f_identity.canPerform(permission::chat_moderator); };
    case Channel::OwnedAreas:
        return [this, l_owner = f_actor.client_identity_id](const ClientIdentity &f_identity) {
            const Area *l_area = m_world.areaById(f_identity.areaId());
            return l_area && l_area->identities().contains(f_identity.id()) && l_area->owners().contains(l_owner);
        };
    default:
        return {};
    }
}

QList<Packet> OocChatActions::packets(const Actor &f_actor, const QString &f_area, const OocMessage &f_seen, const ClientIdentity &f_receiver) const
{
    const QString &l_name = f_seen.name;
    const QString l_area = "[" + f_area + "]";
    ao2::ChatToClient l_chat{.name = l_name, .message = f_seen.message};
    switch (f_seen.channel) {
    case Channel::Area:
        l_chat.from_server = false;
        break;
    case Channel::Cm:
    case Channel::OwnedAreas:
        l_chat.name = "[CM]" + l_name;
        break;
    case Channel::Global:
        l_chat.name = (f_receiver.canPerform(permission::see_ipids) ? "[G][" + f_actor.ipid + "]" : QString("[G]")) + l_area + l_name;
        break;
    case Channel::Advert:
        l_chat.name = m_settings.nickname();
        l_chat.message = "=== Advert ===\n" + l_area + " needs " + f_seen.message + ".";
        break;
    case Channel::Pm:
        l_chat = {.name = m_settings.nickname(), .message = "Message from " + l_name + " (" + QString::number(f_actor.client_identity_id) + "): " + f_seen.message, .from_server = true};
        break;
    case Channel::Moderators:
        l_chat.name = "[M]" + l_name;
        break;
    case Channel::GlobalModerator:
        l_chat.name = "[G]" + l_area + "[" + l_name + "][M]";
        break;
    case Channel::AreaModerator:
        l_chat.name = "[" + l_name + "][M]";
        break;
    }
    return {l_chat.write()};
}

Outcome OocChatActions::say(const Actor &f_actor, int f_area_id, OocMessage f_message)
{
    if (f_message.name.isEmpty()) {
        f_message.name = f_actor.isPlayer() ? f_actor.ooc_name : f_actor.showname;
    }
    const auto l_permission = [&](const ClientIdentity &f_identity) -> Refusal {
        if (const Refusal l_refusal = mayTalk(f_identity, f_area_id, f_message.channel)) {
            return l_refusal;
        }
        // The other channels are commands, and their text went through the
        // filters when it was typed.
        if (f_message.channel == Channel::Area) {
            f_message.message = f_identity.applyTextFilters(f_message.message, TextChannel::Ooc).value_or(QString());
        }
        return f_message.message.isEmpty() ? Refusal(QString()) : std::nullopt; // what a filter took is not talked about
    };
    const Channel l_channel = f_message.channel;
    QString l_area;
    const auto l_change = [&](Action &f_action) -> Refusal {
        if (f_message.message.isEmpty()) {
            return "There is nothing to say.";
        }
        if (f_message.channel != l_channel) {
            return "A plugin cannot move a message to another channel.";
        }
        l_area = f_action.area().name();
        if (f_message.channel == Channel::Area) {
            f_action.log(log_type::OOC, f_message.message);
        }
        if (f_message.channel == Channel::Pm) {
            const ClientIdentity *l_to = m_players.identityById(f_message.to);
            if (!l_to) {
                return "Target ID not found!";
            }
            if (l_to->person().is_pm_muted) {
                return "That user is not receiving PMs.";
            }
            f_action.answer("PM sent to " + QString::number(f_message.to) + ". Message: " + f_message.message);
        }
        return std::nullopt;
    };
    const auto l_packets = [&](const OocMessage &f_seen, const ClientIdentity &f_receiver) { return packets(f_actor, l_area, f_seen, f_receiver); };
    return m_actions.run(kindOf(f_message.channel), f_actor, f_area_id, f_message, l_permission, l_change, l_packets, receivers(f_actor, f_message));
}

} // namespace akashi
