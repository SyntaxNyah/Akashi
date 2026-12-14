#include "server_commands/server_commands.h"

#include "akashi/command_context.h"
#include "akashi/command_spec.h"
#include "akashi/permissions.h"
#include "commands/command_registry.h"
#include "core/broadcaster.h"
#include "core/client_identity.h"
#include "core/client_person.h"
#include "core/player_directory.h"
#include "core/server_settings.h"
#include "plugins/plugin_manager.h"
#include "plugins/service_registry.h"
#include "protocol/ao2/chat.h"
#include "protocol/ao2/moderation.h"
#include "settings/config_store.h"
#include "world/area.h"

#include <QCoreApplication>

#include <functional>

namespace akashi::commands {

ServerCommands::ServerCommands(const PlayerDirectory &f_players, ServerSettings &f_settings, const Broadcaster &f_broadcaster, ConfigStore &f_config) :
    m_players(f_players),
    m_settings(f_settings),
    m_broadcaster(f_broadcaster),
    m_config(f_config)
{}

void ServerCommands::sendNotice(CommandContext &f_context, const QString &f_notice, bool f_global)
{
    QString l_message = "A moderator sent this ";
    if (f_global)
        l_message += "server-wide ";
    l_message += "notice:\n\n" + f_notice;
    f_context.replyToArea(l_message);
    const akashi::Packet l_packet = ao2::NoticeToClient{.message = l_message}.write();
    if (f_global)
        m_broadcaster.toAll(l_packet);
    else
        m_broadcaster.toArea(l_packet, f_context.areaId());
}

void ServerCommands::cmdMods(CommandContext &f_context)
{
    // Everyone may see who is around to ask for help; the where-and-as-
    // whom detail is a staff radar that lets an abuser time their
    // behavior to where staff aren't, so it stays with staff.
    const bool l_staff_radar = f_context.canPerform(akashi::permission::see_staff_presence);
    QStringList l_entries;
    int l_online_count = 0;
    const QList<ClientPerson *> l_clients = m_players.clients();
    for (ClientPerson *l_client : l_clients) {
        if (l_client->isAuthenticated()) {
            l_entries << "---";
            if (m_settings.authType() != AuthType::SIMPLE) {
                l_entries << "Moderator: " + l_client->moderator_name;
            }
            l_entries << "OOC name: " + l_client->active_identity->oocName();
            l_entries << "ID: " + QString::number(l_client->sessionId());
            if (l_staff_radar) {
                if (m_settings.authType() != AuthType::SIMPLE) {
                    l_entries << "Role:" << l_client->aclRoleId();
                }
                l_entries << "Area: " + QString::number(l_client->active_identity->areaId());
                l_entries << "Character: " + l_client->active_identity->character();
            }
            l_online_count++;
        }
    }
    l_entries << "---";
    l_entries << "Total online: " << QString::number(l_online_count);
    f_context.reply(l_entries.join("\n"));
}

void ServerCommands::cmdMotd(CommandContext &f_context)
{
    f_context.reply("=== MOTD ===\r\n" + m_settings.motd() + "\r\n=============");
}

void ServerCommands::cmdSetMotd(CommandContext &f_context)
{
    QString l_motd = f_context.arguments().join(" ");
    m_settings.motd.set(l_motd);
    f_context.reply("MOTD has been changed.");
}

static void cmdAbout(CommandContext &f_context)
{
    const QString l_akashi_about = "Thank you for using akashi! Made with love by scatterflower, with help from in1tiate, Salanto, and mangosarentliterature. akashi " + QCoreApplication::applicationVersion() + ". For documentation and reporting issues, see the source: https://github.com/AttorneyOnline/akashi";
    auto l_plugins = f_context.services()->resolve<PluginManager>(QStringLiteral("akashi.plugins"));
    const QMap<QString, QString> l_abouts = l_plugins ? l_plugins->abouts() : QMap<QString, QString>();

    if (f_context.argc() >= 1) {
        const QString l_name = f_context.argument(0);
        if (l_name.compare(QStringLiteral("akashi"), Qt::CaseInsensitive) == 0)
            f_context.sendPacket("CT", {"The akashi dev team", l_akashi_about});
        else if (l_abouts.contains(l_name))
            f_context.sendPacket("CT", {l_name, l_abouts.value(l_name)});
        else {
            QStringList l_names(QStringLiteral("akashi"));
            l_names += l_abouts.keys();
            f_context.reply("Nothing is registered under \"" + l_name + "\". Try one of: " + l_names.join(", ") + ".");
        }
        return;
    }

    QStringList l_sections(l_akashi_about);
    for (auto it = l_abouts.cbegin(); it != l_abouts.cend(); ++it)
        l_sections << it.key() + ": " + it.value();
    f_context.sendPacket("CT", {"The akashi dev team", l_sections.join("\n\n")});
}

void ServerCommands::cmdReload(CommandContext &f_context)
{
    m_config.reload();
    f_context.reply("Reloaded configurations");
}

void ServerCommands::cmdNotice(CommandContext &f_context)
{
    sendNotice(f_context, f_context.arguments().join(" "));
}

void ServerCommands::cmdNoticeG(CommandContext &f_context)
{
    sendNotice(f_context, f_context.arguments().join(" "), true);
}

void ServerCommands::registerIn(CommandRegistry &f_registry)
{
    f_registry.registerCommand(
        {.name = QStringLiteral("about"), .permissions = {akashi::permission::info_about}, .description = QStringLiteral("Shows who made the server and its plugins; a plugin id shows that one alone."), .arguments = {Argument::text("plugin").from("plugin").orNothing()}},
        cmdAbout, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("mods"), .permissions = {akashi::permission::info_mods}, .description = QStringLiteral("Lists currently logged-in moderators.")},
        std::bind_front(&ServerCommands::cmdMods, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("motd"), .permissions = {akashi::permission::info_motd}, .description = QStringLiteral("Displays the Message of the Day.")},
        std::bind_front(&ServerCommands::cmdMotd, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("set_motd"), .aliases = {QStringLiteral("setmotd")}, .permissions = {akashi::permission::motd}, .description = QStringLiteral("Sets the Message of the Day."), .arguments = {Argument::rest("message")}},
        std::bind_front(&ServerCommands::cmdSetMotd, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("reload"), .permissions = {akashi::permission::super}, .description = QStringLiteral("Reloads server configuration.")},
        std::bind_front(&ServerCommands::cmdReload, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("notice"), .permissions = {akashi::permission::send_notice}, .description = QStringLiteral("Sends a notice to the area."), .arguments = {Argument::rest("message")}},
        std::bind_front(&ServerCommands::cmdNotice, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("noticeg"), .permissions = {akashi::permission::send_notice}, .description = QStringLiteral("Sends a server-wide notice."), .arguments = {Argument::rest("message")}},
        std::bind_front(&ServerCommands::cmdNoticeG, this), QStringLiteral("core"));
}

} // namespace akashi::commands
