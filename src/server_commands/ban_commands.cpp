#include "server_commands/ban_commands.h"

#include "akashi/command_context.h"
#include "akashi/command_spec.h"
#include "akashi/permissions.h"
#include "commands/command_registry.h"
#include "core/ban_store.h"
#include "core/client_identity.h"
#include "core/client_person.h"
#include "core/moderation_service.h"
#include "core/player_directory.h"
#include "core/server_settings.h"
#include "server_commands/command_helpers.h"
#include "shared/text.h"

#include <QDateTime>
#include <QRegularExpression>

#include <algorithm>
#include <functional>
#include <optional>
#include <utility>

namespace akashi::commands {

BanCommands::BanCommands(const PlayerDirectory &f_players, const BanStore &f_bans, const ServerSettings &f_settings, CoreModerationService &f_moderation) :
    m_players(f_players),
    m_bans(f_bans),
    m_settings(f_settings),
    m_moderation(f_moderation)
{}

// The length of a ban as typed, "perma" for one without an end. Tells the
// moderator when it makes no sense.
static std::optional<qint64> banDuration(CommandContext &f_context, const QString &f_text)
{
    if (f_text == QStringLiteral("perma")) {
        return BanInfo::PERMANENT;
    }
    const std::optional<qint64> l_seconds = parseDuration(f_text);
    if (!l_seconds) {
        f_context.reply("Invalid time format. Format example: 1h30m");
    }
    return l_seconds;
}

static void describeBan(QStringList &f_lines, const BanInfo &f_ban)
{
    f_lines << "Ban ID: " + QString::number(f_ban.id);
    f_lines << "Affected IPID: " + f_ban.ipid;
    f_lines << "Affected HDID: " + f_ban.hdid;
    f_lines << "Reason for ban: " + f_ban.reason;
    f_lines << "Date of ban: " + f_ban.issued().toString("MM/dd/yyyy, hh:mm");
    f_lines << "Ban lasts until: " + f_ban.untilText("The heat death of the universe");
    f_lines << "Moderator: " + f_ban.moderator;
    f_lines << "-----";
}

// The /ban door: parses the duration and phrases the replies; the act
// itself is the server's ban verb. This door's KB carries the ban id and
// the until text.
void BanCommands::cmdBan(CommandContext &f_context)
{
    const QString l_args_str = f_context.text("reason");

    const std::optional<qint64> l_duration_seconds = banDuration(f_context, f_context.argument(1));
    if (!l_duration_seconds) {
        return;
    }

    const QString l_moderator = moderatorFor(f_context, m_settings, "moderator");

    const Person l_person = personArgument(f_context);
    const auto l_result = m_moderation.banPlayers(
        l_person, *l_duration_seconds, l_args_str, l_moderator, QStringLiteral("Permanently."),
        [&l_args_str](int f_ban_id, const QString &f_until) {
            return l_args_str + "\nID: " + QString::number(f_ban_id) + "\nUntil: " + f_until;
        });

    if (!l_result.saved) {
        f_context.reply("The ban could not be saved, so they can come back. The server log says why.");
        return;
    }
    QStringList l_answer{"Banned " + describePerson(l_person) + " for reason: " + l_args_str,
                         "Ban ID: " + QString::number(l_result.ban_id) + ", removed " + QString::number(l_result.clients_kicked) + " client(s)."};
    if (!l_person.was_seen) {
        l_answer.append("Nobody like that has been here lately, so please check it. /unban takes the ban back.");
    }
    f_context.reply(l_answer.join("\n"));
}

// The /kick door: all clients of the person; the act itself is the server's
// kick verb.
void BanCommands::cmdKick(CommandContext &f_context)
{
    const Person l_person = personArgument(f_context);
    const QString l_reason = f_context.text("reason");
    const QList<ClientPerson *> l_targets = m_players.clientsOfPerson(l_person.ipid, l_person.hwid);
    if (l_targets.isEmpty()) {
        f_context.reply("Nobody was kicked: " + describePerson(l_person) + " is not here.");
        return;
    }
    m_moderation.kickClients(l_targets, l_person.ipid, l_reason, moderatorFor(f_context, m_settings, "Moderator"));
    f_context.reply("Kicked " + QString::number(l_targets.size()) + " client(s) of " + describePerson(l_person) + " for reason: " + l_reason);
}

void BanCommands::cmdBans(CommandContext &f_context)
{
    QStringList l_recent_bans;
    l_recent_bans << "Last 5 bans:";
    l_recent_bans << "-----";
    const QList<BanInfo> l_bans_list = m_bans.recent();
    for (const BanInfo &l_ban : l_bans_list) {
        describeBan(l_recent_bans, l_ban);
    }
    f_context.reply(l_recent_bans.join("\n"));
}

static QString numbersAsText(const QList<int> &f_numbers)
{
    QStringList l_texts;
    for (const int l_number : f_numbers) {
        l_texts.append(QString::number(l_number));
    }
    return l_texts.join(", ");
}

// Who left lately, to ban or mute them afterwards.
void BanCommands::cmdLeft(CommandContext &f_context)
{
    static const int s_shown = 15;
    const QString l_search = f_context.text("search");
    const bool l_shows_ipids = f_context.canPerform(akashi::permission::see_ipids);
    const QDateTime l_now = QDateTime::currentDateTime();
    QStringList l_lines;
    for (const LeftPerson &l_left : m_moderation.leftPeople()) {
        if (!l_left.person.name.contains(l_search, Qt::CaseInsensitive)) {
            continue;
        }
        const qint64 l_seconds = l_left.left_at.secsTo(l_now);
        QString l_line = QStringLiteral("L%1: %2, had ID %3, left %4 ago").arg(QString::number(l_left.number), l_left.person.name, QString::number(l_left.client_id), l_seconds < 120 ? QString::number(l_seconds) + " seconds" : QString::number(l_seconds / 60) + " minutes");
        if (l_shows_ipids) {
            l_line += ", IPID " + l_left.person.ipid;
        }
        if (!m_players.clientsOfPerson(l_left.person.ipid, l_left.person.hwid).isEmpty()) {
            l_line += " (they or somebody at the same address is here)";
        }
        l_lines.append(l_line);
    }
    if (l_lines.isEmpty()) {
        f_context.reply(l_search.isEmpty() ? "Nobody has left since the server started." : "Nobody like that has left lately.");
        return;
    }
    // Without a search only the last ones, which are at the bottom of the chat.
    if (l_search.isEmpty() && l_lines.size() > s_shown) {
        l_lines = l_lines.last(s_shown);
        l_lines.prepend("The last " + QString::number(s_shown) + ", /left <name> searches further back:");
    }
    l_lines.append("The L number works like an ID, for example /ban L3 1d spam.");
    f_context.reply(l_lines.join("\n"));
}

void BanCommands::cmdUnban(CommandContext &f_context)
{
    const int l_ban_id = f_context.number("ban_id");
    const QList<int> l_entries = m_bans.entriesOf(l_ban_id);
    if (!m_bans.end(l_ban_id)) {
        f_context.reply("Couldn't invalidate ban " + f_context.argument(0) + ", are you sure it exists?");
        return;
    }
    QString l_answer = "Successfully invalidated ban " + f_context.argument(0) + ".";
    if (l_entries.size() > 1) {
        l_answer += " It covered several computers, so these entries ended together: " + numbersAsText(l_entries) + ".";
    }
    f_context.reply(l_answer);
}

void BanCommands::cmdBanInfo(CommandContext &f_context)
{
    const QString l_wanted = f_context.argument(0);
    QString l_type = f_context.text("type");
    static const QRegularExpression s_number(QStringLiteral("^[0-9]{1,6}$"));
    if (l_type == "auto") {
        l_type = s_number.match(l_wanted).hasMatch() ? "banid" : "player";
    }

    QList<BanInfo> l_bans;
    if (l_type == "player" || l_type == "ipid") {
        QString l_error;
        const std::optional<Person> l_person = m_moderation.findPerson(l_wanted, l_error);
        if (!l_person) {
            f_context.reply(l_error);
            return;
        }
        l_bans = m_bans.byIpid(l_person->ipid);
        if (!l_person->hwid.isEmpty()) {
            const QList<BanInfo> l_by_hwid = m_bans.byHwid(l_person->hwid);
            for (const BanInfo &l_ban : l_by_hwid) {
                if (std::none_of(l_bans.begin(), l_bans.end(), [&](const BanInfo &f_other) { return f_other.id == l_ban.id; })) {
                    l_bans.append(l_ban);
                }
            }
        }
    }
    else if (l_type == "hdid") {
        l_bans = m_bans.byHwid(l_wanted);
    }
    else if (const std::optional<BanInfo> l_ban = m_bans.byId(l_wanted.toInt())) {
        l_bans.append(*l_ban);
    }

    QStringList l_ban_info{"Ban Info for " + l_wanted, "-----"};
    for (const BanInfo &l_ban : std::as_const(l_bans)) {
        describeBan(l_ban_info, l_ban);
    }
    if (l_bans.isEmpty()) {
        l_ban_info.append(l_type == "banid" ? "There is no ban with this number. For a player type /baninfo " + l_wanted + " player." : QString("No bans."));
    }
    f_context.reply(l_ban_info.join("\n"));
}

// The /kick_uid door: one client only; the act itself is the server's
// kick verb, so unlike before this door leaves a log entry like /kick.
void BanCommands::cmdKickUid(CommandContext &f_context)
{
    const QString l_reason = f_context.text("reason");

    if (auto l_target = f_context.resolveTarget()) {
        const QString l_moderator = moderatorFor(f_context, m_settings, "Moderator");
        m_moderation.kickClients({&l_target->identity().person()}, l_target->ipid(), l_reason, l_moderator);
        f_context.reply("Kicked client with UID " + f_context.argument(0) + " for reason: " + l_reason);
    }
}

void BanCommands::cmdUpdateBan(CommandContext &f_context)
{
    const int l_ban_id = f_context.number("ban_id");
    const QString l_field = f_context.text("field");
    bool l_is_done = false;
    if (l_field == "duration") {
        const std::optional<qint64> l_duration_seconds = banDuration(f_context, f_context.text("value"));
        if (!l_duration_seconds) {
            return;
        }
        l_is_done = m_bans.setDuration(l_ban_id, *l_duration_seconds);
    }
    else if (l_field == "reason") {
        l_is_done = m_bans.setReason(l_ban_id, f_context.text("value"));
    }
    if (!l_is_done) {
        f_context.reply("There was an error updating the ban. Please confirm the ban ID is valid.");
        return;
    }
    f_context.reply("Ban updated.");
}

void BanCommands::cmdKickOther(CommandContext &f_context)
{
    // The address alone could be a whole school, and a client makes up its
    // hardware id. Only both together are the same person.
    int l_kicked = 0;
    const QList<ClientPerson *> l_clients = m_players.clientsByIpid(f_context.ipid());
    for (ClientPerson *l_client : l_clients) {
        if (l_client != &f_context.identity().person() && l_client->hwid == f_context.hwid()) {
            l_client->closeConnection();
            ++l_kicked;
        }
    }
    f_context.reply("Kicked " + QString::number(l_kicked) + " multiclients from the server.");
}

void BanCommands::registerIn(CommandRegistry &f_registry)
{
    f_registry.registerCommand(
        {.name = QStringLiteral("ban"), .permissions = {akashi::permission::ban}, .description = QStringLiteral("Bans a person with all of their clients, also when they have left."), .arguments = {Argument::of("person", "person"), Argument::text("duration").suggesting({"1h", "1d", "7d", "30d", "perma"}).meaning("a time span like 1d12h, or perma"), Argument::rest("reason")}},
        std::bind_front(&BanCommands::cmdBan, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("kick"), .permissions = {akashi::permission::kick}, .description = QStringLiteral("Kicks all clients of a person."), .arguments = {Argument::of("person", "person"), Argument::rest("reason")}},
        std::bind_front(&BanCommands::cmdKick, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("kick_uid"), .aliases = {QStringLiteral("kickuid")}, .permissions = {akashi::permission::kick}, .description = QStringLiteral("Kicks a single client by UID."), .arguments = {Argument::of("person", "person"), Argument::rest("reason")}},
        std::bind_front(&BanCommands::cmdKickUid, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("kick_other"), .aliases = {QStringLiteral("kickother")}, .permissions = {akashi::permission::user}, .description = QStringLiteral("Kicks your other connected clients.")},
        std::bind_front(&BanCommands::cmdKickOther, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("bans"), .permissions = {akashi::permission::ban}, .description = QStringLiteral("Lists the last 5 bans.")},
        std::bind_front(&BanCommands::cmdBans, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("baninfo"), .permissions = {akashi::permission::ban}, .description = QStringLiteral("Looks up a ban by its number, or the bans of a person."), .arguments = {Argument::text("id").from("person").meaning("the number of a ban, or a person"), Argument::choice("type", {"auto", "banid", "player", "ipid", "hdid"}).defaultsTo("auto")}},
        std::bind_front(&BanCommands::cmdBanInfo, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("update_ban"), .aliases = {QStringLiteral("updateban")}, .permissions = {akashi::permission::ban}, .description = QStringLiteral("Updates a ban's duration or reason."), .arguments = {Argument::number("ban_id"), Argument::choice("field", {"duration", "reason"}), Argument::rest("value")}},
        std::bind_front(&BanCommands::cmdUpdateBan, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("unban"), .permissions = {akashi::permission::ban}, .description = QStringLiteral("Invalidates a ban by its ID."), .arguments = {Argument::number("ban_id")}},
        std::bind_front(&BanCommands::cmdUnban, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("left"), .permissions = {akashi::permission::kick, akashi::permission::ban, akashi::permission::sanction_mute}, .description = QStringLiteral("Lists who left lately, with a number to ban or mute them by."), .arguments = {Argument::rest("search").orNothing()}},
        std::bind_front(&BanCommands::cmdLeft, this), QStringLiteral("core"));
}

} // namespace akashi::commands
