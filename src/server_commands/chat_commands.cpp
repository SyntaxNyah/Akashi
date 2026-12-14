#include "server_commands/chat_commands.h"

#include "akashi/command_context.h"
#include "akashi/command_spec.h"
#include "akashi/permissions.h"
#include "commands/command_registry.h"
#include "core/actions/ooc_chat_actions.h"
#include "core/client_identity.h"
#include "core/client_person.h"
#include "world/world.h"

#include <functional>

namespace akashi::commands {

ChatCommands::ChatCommands(OocChatActions &f_ooc_chat_actions, World &f_world) :
    m_ooc_chat_actions(f_ooc_chat_actions),
    m_world(f_world)
{}

void ChatCommands::say(CommandContext &f_context, const OocMessage &f_message, int f_area_id)
{
    const Actor l_actor = f_context.identity().actor();
    const Outcome l_outcome = m_ooc_chat_actions.say(l_actor, f_area_id, f_message);
    if (!l_outcome.text.isEmpty()) {
        f_context.reply(l_outcome.text);
    }
}

void ChatCommands::say(CommandContext &f_context, ooc::Channel f_channel)
{
    say(f_context, {.message = f_context.arguments().join(" "), .channel = f_channel}, f_context.areaId());
}

void ChatCommands::cmdG(CommandContext &f_context)
{
    say(f_context, ooc::Channel::Global);
}

void ChatCommands::cmdNeed(CommandContext &f_context)
{
    say(f_context, ooc::Channel::Advert);
}

static void cmdToggleGlobal(CommandContext &f_context)
{
    ClientPerson &l_self = f_context.identity().person();
    l_self.is_global_enabled = !l_self.is_global_enabled;
    QString l_str_en = l_self.is_global_enabled ? "shown" : "hidden";
    f_context.reply("Global chat set to " + l_str_en);
}

void ChatCommands::cmdPM(CommandContext &f_context)
{
    if (const auto l_target = f_context.resolveTarget()) {
        say(f_context, {.message = f_context.arguments().mid(1).join(" "), .channel = ooc::Channel::Pm, .to = l_target->identityId()}, f_context.areaId());
    }
}

static void cmdAnnounce(CommandContext &f_context)
{
    f_context.replyToServer("=== Announcement ===\r\n" + f_context.arguments().join(" ") + "\r\n=============");
}

void ChatCommands::cmdM(CommandContext &f_context)
{
    say(f_context, ooc::Channel::Moderators);
}

void ChatCommands::cmdGM(CommandContext &f_context)
{
    say(f_context, ooc::Channel::GlobalModerator);
}

void ChatCommands::cmdLM(CommandContext &f_context)
{
    say(f_context, ooc::Channel::AreaModerator);
}

static void cmdMutePM(CommandContext &f_context)
{
    ClientPerson &l_self = f_context.identity().person();
    l_self.is_pm_muted = !l_self.is_pm_muted;
    QString l_str_en = l_self.is_pm_muted ? "muted" : "unmuted";
    f_context.reply("PM's are now " + l_str_en);
}

static void cmdToggleAdverts(CommandContext &f_context)
{
    ClientPerson &l_self = f_context.identity().person();
    l_self.is_advert_enabled = !l_self.is_advert_enabled;
    QString l_str_en = l_self.is_advert_enabled ? "on" : "off";
    f_context.reply("Advertisements turned " + l_str_en);
}

void ChatCommands::cmdA(CommandContext &f_context)
{
    bool ok;
    int l_area_id = f_context.argument(0).toInt(&ok);
    if (!ok) {
        f_context.reply("This does not look like a valid AreaID.");
        return;
    }
    if (l_area_id < 0 || l_area_id >= m_world.areaCount()) {
        f_context.reply("This does not look like a valid AreaID.");
        return;
    }

    say(f_context, {.message = f_context.arguments().mid(1).join(" "), .channel = ooc::Channel::Cm}, l_area_id);
}

void ChatCommands::cmdS(CommandContext &f_context)
{
    say(f_context, ooc::Channel::OwnedAreas);
}

void ChatCommands::registerIn(CommandRegistry &f_registry)
{
    f_registry.registerCommand(
        {.name = QStringLiteral("g"), .permissions = {permission::messaging_g}, .description = QStringLiteral("Sends a message to the global chat."), .arguments = {Argument::rest("message")}},
        std::bind_front(&ChatCommands::cmdG, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("need"), .permissions = {permission::messaging_need}, .description = QStringLiteral("Sends a player advert to everyone with adverts enabled."), .arguments = {Argument::rest("message")}},
        std::bind_front(&ChatCommands::cmdNeed, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("toggleglobal"), .permissions = {permission::messaging_toggleglobal}, .description = QStringLiteral("Toggles whether you receive global chat.")},
        cmdToggleGlobal, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("pm"), .permissions = {permission::messaging_pm}, .description = QStringLiteral("Sends a private message to a client."), .arguments = {Argument::of("person", "person"), Argument::rest("message")}},
        std::bind_front(&ChatCommands::cmdPM, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("announce"), .permissions = {permission::announcer}, .description = QStringLiteral("Sends an announcement to the whole server."), .arguments = {Argument::rest("message")}},
        cmdAnnounce, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("m"), .permissions = {permission::chat_moderator}, .description = QStringLiteral("Sends a message to the moderator chat."), .arguments = {Argument::rest("message")}},
        std::bind_front(&ChatCommands::cmdM, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("gm"), .permissions = {permission::chat_moderator}, .description = QStringLiteral("Sends a global message tagged as a moderator."), .arguments = {Argument::rest("message")}},
        std::bind_front(&ChatCommands::cmdGM, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("lm"), .permissions = {permission::chat_moderator}, .description = QStringLiteral("Sends an area message tagged as a moderator."), .arguments = {Argument::rest("message")}},
        std::bind_front(&ChatCommands::cmdLM, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("mutepm"), .permissions = {permission::messaging_mutepm}, .description = QStringLiteral("Toggles whether you receive private messages.")},
        cmdMutePM, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("toggleadverts"), .permissions = {permission::messaging_toggleadverts}, .description = QStringLiteral("Toggles whether you receive player adverts.")},
        cmdToggleAdverts, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("a"), .permissions = {permission::messaging_a}, .description = QStringLiteral("Sends a message to an area you own."), .arguments = {Argument::number("area").atLeast(0), Argument::rest("message")}},
        std::bind_front(&ChatCommands::cmdA, this), QStringLiteral("core"));

    f_registry.registerCommand({"s", {}, {permission::messaging_s}, 0, "/s <message>", "Sends a message to every area you own."}, std::bind_front(&ChatCommands::cmdS, this), "core");
}

} // namespace akashi::commands
