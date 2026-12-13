#include "server_commands/moderation_commands.h"

#include "akashi/command_context.h"
#include "akashi/command_spec.h"
#include "core/actions/area_actions.h"
#include "core/broadcaster.h"
#include "core/client_identity.h"
#include "core/client_session.h"
#include "core/command_service.h"
#include "core/db_manager.h"
#include "core/moderation_service.h"
#include "core/permission_registry.h"
#include "core/player_directory.h"
#include "core/scheduler.h"
#include "core/server_context.h"
#include "core/server_parts.h"
#include "core/server_settings.h"
#include "core/text_data.h"
#include "plugins/plugin_manager.h"
#include "plugins/service_registry.h"
#include "protocol/ao2/chat.h"
#include "shared/random.h"
#include "shared/text.h"
#include "world/area.h"
#include "world/floor.h"
#include "world/world.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <functional>
#include <optional>
#include <utility>

namespace akashi::commands {

// The length of a ban as typed, "perma" for one without an end. Tells the
// moderator when it makes no sense.
static std::optional<qint64> banDuration(CommandContext &f_context, const QString &f_text)
{
    if (f_text == QStringLiteral("perma")) {
        return DbManager::BanInfo::PERMANENT;
    }
    const std::optional<qint64> l_seconds = parseDuration(f_text);
    if (!l_seconds) {
        f_context.reply("Invalid time format. Format example: 1h30m");
    }
    return l_seconds;
}

static void describeBan(QStringList &f_lines, const DbManager::BanInfo &f_ban)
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

static Person personArgument(CommandContext &f_context) { return f_context.value("person").value<Person>(); }

static QString describePerson(const Person &f_person)
{
    if (f_person.ipid.isEmpty()) {
        return "the hardware ID " + f_person.hwid;
    }
    return f_person.name == f_person.ipid ? f_person.ipid : f_person.name + " (IPID " + f_person.ipid + ")";
}

static QString moderatorFor(CommandContext &f_context, const QString &f_without_accounts)
{
    return f_context.parts().settings->authType() == AuthType::ADVANCED ? f_context.moderatorName() : f_without_accounts;
}

static void sendNotice(CommandContext &f_context, const QString &f_notice, bool f_global = false)
{
    QString l_message = "A moderator sent this ";
    if (f_global)
        l_message += "server-wide ";
    l_message += "notice:\n\n" + f_notice;
    f_context.replyToArea(l_message);
    const akashi::Packet l_packet = ao2::NoticeToClient{.message = l_message}.write();
    if (f_global)
        f_context.parts().broadcaster->toAll(l_packet);
    else
        f_context.parts().broadcaster->toArea(l_packet, f_context.areaId());
}

// The /ban door: parses the duration and phrases the replies; the act
// itself is the server's ban verb. This door's KB carries the ban id and
// the until text.
void cmdBan(CommandContext &f_context)
{
    const QString l_args_str = f_context.text("reason");

    const std::optional<qint64> l_duration_seconds = banDuration(f_context, f_context.argument(1));
    if (!l_duration_seconds) {
        return;
    }

    const QString l_moderator = moderatorFor(f_context, "moderator");

    const Person l_person = personArgument(f_context);
    const auto l_result = f_context.parts().moderation->banPlayers(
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
void cmdKick(CommandContext &f_context)
{
    const Person l_person = personArgument(f_context);
    const QString l_reason = f_context.text("reason");
    const QList<akashi::ClientSession *> l_targets = f_context.parts().players->clientsOfPerson(l_person.ipid, l_person.hwid);
    if (l_targets.isEmpty()) {
        f_context.reply("Nobody was kicked: " + describePerson(l_person) + " is not here.");
        return;
    }
    f_context.parts().moderation->kickClients(l_targets, l_person.ipid, l_reason, moderatorFor(f_context, "Moderator"));
    f_context.reply("Kicked " + QString::number(l_targets.size()) + " client(s) of " + describePerson(l_person) + " for reason: " + l_reason);
}

void cmdMods(CommandContext &f_context)
{
    // Everyone may see who is around to ask for help; the where-and-as-
    // whom detail is a staff radar that lets an abuser time their
    // behavior to where staff aren't, so it stays with staff.
    const bool l_staff_radar = f_context.canPerform(akashi::permission::see_staff_presence);
    QStringList l_entries;
    int l_online_count = 0;
    const QVector<akashi::ClientSession *> l_clients = f_context.parts().players->sessions();
    for (akashi::ClientSession *l_client : l_clients) {
        if (l_client->isAuthenticated()) {
            l_entries << "---";
            if (f_context.parts().settings->authType() != AuthType::SIMPLE) {
                l_entries << "Moderator: " + l_client->moderatorName();
            }
            l_entries << "OOC name: " + l_client->name();
            l_entries << "ID: " + QString::number(l_client->sessionId());
            if (l_staff_radar) {
                if (f_context.parts().settings->authType() != AuthType::SIMPLE) {
                    l_entries << "Role:" << l_client->aclRoleId();
                }
                l_entries << "Area: " + QString::number(l_client->areaId());
                l_entries << "Character: " + l_client->character();
            }
            l_online_count++;
        }
    }
    l_entries << "---";
    l_entries << "Total online: " << QString::number(l_online_count);
    f_context.reply(l_entries.join("\n"));
}

// The caller's permissions, asked the way the dispatcher asks.
static std::function<bool(const QString &)> callerPermissions(CommandContext &f_context)
{
    return [&f_context](const QString &f_permission) {
        return f_context.canPerform(f_permission);
    };
}

// The areas where this caller may use a command, capped for
// readability, with the overflow counted instead of hidden.
static QString areasWhereUsable(CommandContext &f_context, CommandService *f_registry, const QString &f_name)
{
    QStringList l_open;
    int l_open_count = 0;
    const int l_area_count = f_context.parts().world->areaCount();
    for (int i = 0; i < l_area_count; i++) {
        if (i == f_context.areaId())
            continue;
        if (f_registry->canUse(f_name, [&f_context, i](const QString &f_permission) { return f_context.canPerformIn(f_permission, i); })) {
            l_open_count++;
            if (l_open.size() < 3)
                l_open << f_context.parts().world->areaName(i);
        }
    }
    if (l_open.isEmpty())
        return {};
    QString l_text = l_open.join(", ");
    if (l_open_count > l_open.size())
        l_text += ", +" + QString::number(l_open_count - l_open.size()) + " more";
    return l_text;
}

void cmdCommands(CommandContext &f_context)
{
    QStringList l_entries;
    l_entries << "Allowed commands:";

    // Verbs closed here but open in another area's offers are annotated,
    // never hidden - a command blinking away reads as "removed".
    QStringList l_elsewhere;
    CommandService *l_registry = f_context.parts().commands;
    for (const QString &l_name : l_registry->commandNames()) {
        auto l_spec = l_registry->spec(l_name);
        if (!l_spec)
            continue;
        QString l_info = "/" + l_name;
        if (!l_spec->aliases.isEmpty()) {
            l_info += " [aka: " + l_spec->aliases.join(", ") + "]";
        }
        if (l_registry->canUse(l_name, callerPermissions(f_context))) {
            l_entries << l_info;
            continue;
        }
        const QString l_where = areasWhereUsable(f_context, l_registry, l_name);
        if (!l_where.isEmpty()) {
            l_elsewhere << l_info + " (" + l_where + ")";
        }
    }
    if (!l_elsewhere.isEmpty()) {
        l_entries << "Elsewhere on this server:" << l_elsewhere;
    }
    f_context.reply(l_entries.join("\n"));
}

void cmdHelp(CommandContext &f_context)
{
    CommandService *l_registry = f_context.parts().commands;

    if (f_context.argc() == 0) {
        f_context.reply("Type /help <command> for help on a specific command, or /help all to list all commands.");
        return;
    }

    QString l_command_name = f_context.argument(0).toLower();

    auto l_check_permission = [&f_context, l_registry](const QString &f_command_name) -> bool {
        return l_registry->canUse(f_command_name, callerPermissions(f_context));
    };

    QString l_message = "==Help==\n";

    if (l_command_name == "all") {
        QStringList l_entries;
        for (const QString &l_name : l_registry->commandNames()) {
            if (l_check_permission(l_name)) {
                l_entries.append(l_registry->help(l_name));
            }
        }
        f_context.reply(l_message + l_entries.join("\n\n"));
        return;
    }

    if (!l_registry->contains(l_command_name)) {
        f_context.reply(l_message + "Unable to find the command " + l_command_name + ".");
        return;
    }

    if (!l_check_permission(l_command_name)) {
        // A verb closed here may resolve in another area's offers - say
        // where instead of reading as "no such power anywhere".
        QString l_refusal = l_message + "You are not allowed to use the command " + l_command_name + ".";
        const QString l_where = areasWhereUsable(f_context, l_registry, l_command_name);
        if (!l_where.isEmpty())
            l_refusal += " It works in: " + l_where + ".";
        f_context.reply(l_refusal);
        return;
    }

    f_context.reply(l_message + l_registry->help(l_command_name));
}

// One contribution phrased for a player. A personal grant is reported as
// existing, never by the identity behind it - /why must not become
// alt-linkage reconnaissance.
static QString describeContribution(CommandContext &f_context, const akashi::Contribution &f_contribution)
{
    switch (f_contribution.kind) {
    case akashi::Contribution::Kind::Role:
    {
        // The keyring an area's owners wear reads as what it is rather
        // than as a role id nobody logs into.
        if (f_contribution.id == QStringLiteral("@cm"))
            return QStringLiteral("being CM in this area");
        const bool l_super = f_context.parts().roles->roleById(f_contribution.id).canPerform(akashi::permission::super);
        return "the role \"" + f_contribution.id + "\"" + (l_super ? QStringLiteral(" (holds every permission)") : QString());
    }
    case akashi::Contribution::Kind::Source:
        return f_contribution.because;
    case akashi::Contribution::Kind::Grant:
        break;
    }
    const akashi::Grant &l_grant = *f_contribution.grant;
    QString l_audience;
    switch (l_grant.audience.kind) {
    case akashi::AudienceKind::Everyone:
        l_audience = QStringLiteral("everyone");
        break;
    case akashi::AudienceKind::Participants:
        l_audience = QStringLiteral("participants");
        break;
    case akashi::AudienceKind::Role:
        l_audience = QStringLiteral("role \"") + l_grant.audience.role_id + QStringLiteral("\"");
        break;
    case akashi::AudienceKind::Person:
        l_audience = QStringLiteral("a personal grant");
        break;
    }
    QString l_place;
    switch (l_grant.scope) {
    case akashi::GrantScope::Server:
        l_place = QStringLiteral("a server-scope grant");
        break;
    case akashi::GrantScope::Floor:
        l_place = QStringLiteral("this floor's offer");
        break;
    case akashi::GrantScope::Area:
        l_place = QStringLiteral("this area's offer");
        break;
    }
    return l_place + " to " + l_audience + " (" + l_grant.owner + ")";
}

// The verdict line for one permission: the decisive fact first - a mask
// outranks any grant - and, when refused here, where it does resolve.
static QString whyLine(CommandContext &f_context, const ClientIdentity *f_subject, const QString &f_permission)
{
    const akashi::Resolution l_resolution = f_subject->explainPermission(f_permission);
    if (!l_resolution.masked_by.isEmpty()) {
        return "[x] " + f_permission + " - blocked by the \"" + l_resolution.masked_by.join("\", \"") + "\" sanction; a sanction overrides every grant.";
    }
    if (!l_resolution.contributions.isEmpty()) {
        return "[+] " + f_permission + " - granted by " + describeContribution(f_context, l_resolution.contributions.first()) + ".";
    }
    QString l_line = "[x] " + f_permission + " - no role grant and nothing offers it here.";
    QStringList l_open;
    int l_open_count = 0;
    const int l_area_count = f_context.parts().world->areaCount();
    for (int i = 0; i < l_area_count; i++) {
        if (i == f_subject->areaId())
            continue;
        if (f_subject->canPerformIn(f_permission, i)) {
            l_open_count++;
            if (l_open.size() < 3)
                l_open << f_context.parts().world->areaName(i);
        }
    }
    if (!l_open.isEmpty()) {
        l_line += " It works in: " + l_open.join(", ");
        if (l_open_count > l_open.size())
            l_line += ", +" + QString::number(l_open_count - l_open.size()) + " more";
        l_line += ".";
    }
    return l_line;
}

void cmdWhy(CommandContext &f_context)
{
    // The two-argument form asks about another player.
    const ClientIdentity *l_subject = &f_context.identity();
    QString l_query = f_context.argument(0);
    if (f_context.argc() == 2) {
        const auto l_target = f_context.resolveTarget();
        if (!l_target) {
            return;
        }
        l_subject = f_context.parts().players->identityById(l_target->identityId());
        l_query = f_context.argument(1);
    }
    l_query = l_query.toLower();
    if (l_query.startsWith(QLatin1Char('/')))
        l_query.remove(0, 1);

    QStringList l_lines;
    CommandService *l_registry = f_context.parts().commands;
    if (l_registry->contains(l_query)) {
        // Players think in commands: resolve the binding, explain every
        // permission the command can ask for, and surface the declared
        // escalation and immunity - the parts outside canPerform.
        const auto l_spec = l_registry->spec(l_query);
        QStringList l_permissions;
        const auto l_collect = [&l_permissions](const RequiredPermissions &f_required) {
            for (const QString &l_permission : f_required.names())
                if (!l_permissions.contains(l_permission))
                    l_permissions.append(l_permission);
        };
        if (l_spec->variants.isEmpty()) {
            l_lines << "/" + l_spec->name + " needs: " + l_spec->permissions.describe();
            l_collect(l_spec->permissions);
        }
        else {
            for (const CommandVariant &l_variant : l_spec->variants) {
                l_lines << l_variant.usage + " needs: " + l_variant.permissions.describe();
                l_collect(l_variant.permissions);
            }
        }
        if (!l_spec->escalates_to.isEmpty()) {
            l_lines << "Also needs " + l_spec->escalates_to + (l_spec->escalates_when.isEmpty() ? QString() : " when " + l_spec->escalates_when) + ".";
            if (!l_permissions.contains(l_spec->escalates_to))
                l_permissions.append(l_spec->escalates_to);
        }
        if (!l_spec->target_immune_if.isEmpty())
            l_lines << "Cannot target holders of " + l_spec->target_immune_if + ".";
        for (const QString &l_permission : std::as_const(l_permissions))
            l_lines << whyLine(f_context, l_subject, l_permission);
    }
    else if (f_context.parts().permissions->isRegistered(l_query)) {
        l_lines << whyLine(f_context, l_subject, l_query);
    }
    else {
        f_context.reply("There is no command or permission named \"" + l_query + "\".");
        return;
    }
    f_context.reply(l_lines.join("\n"));
}

void cmdDumpGrants(CommandContext &f_context)
{
    // One store, so the dump is one sorted list; each row says which
    // place it stands in. Behind see_ipids, so person keys print in the
    // clear like the rest of the moderation surface.
    QStringList l_lines;
    l_lines << "== Stored grants ==";
    const QList<akashi::Grant> l_grants = f_context.parts().permissions->grants();
    for (const akashi::Grant &l_grant : l_grants)
        l_lines << "  " + akashi::describeGrant(l_grant, f_context.server()->placeName(l_grant));
    l_lines << "Roles worn here and live offers (ownership, the area's lock) resolve per query and are not listed.";
    f_context.reply(l_lines.join("\n"));
}

void cmdMotd(CommandContext &f_context)
{
    f_context.reply("=== MOTD ===\r\n" + f_context.parts().settings->motd() + "\r\n=============");
}

void cmdSetMotd(CommandContext &f_context)
{
    QString l_motd = f_context.arguments().join(" ");
    f_context.parts().settings->motd.set(l_motd);
    f_context.reply("MOTD has been changed.");
}

void cmdBans(CommandContext &f_context)
{
    QStringList l_recent_bans;
    l_recent_bans << "Last 5 bans:";
    l_recent_bans << "-----";
    const QList<DbManager::BanInfo> l_bans_list = f_context.parts().database->recentBans();
    for (const DbManager::BanInfo &l_ban : l_bans_list) {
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
void cmdLeft(CommandContext &f_context)
{
    static const int s_shown = 15;
    const QString l_search = f_context.text("search");
    const bool l_shows_ipids = f_context.canPerform(akashi::permission::see_ipids);
    const QDateTime l_now = QDateTime::currentDateTime();
    QStringList l_lines;
    for (const LeftPerson &l_left : f_context.parts().moderation->leftPeople()) {
        if (!l_left.person.name.contains(l_search, Qt::CaseInsensitive)) {
            continue;
        }
        const qint64 l_seconds = l_left.left_at.secsTo(l_now);
        QString l_line = QStringLiteral("L%1: %2, had ID %3, left %4 ago").arg(QString::number(l_left.number), l_left.person.name, QString::number(l_left.client_id), l_seconds < 120 ? QString::number(l_seconds) + " seconds" : QString::number(l_seconds / 60) + " minutes");
        if (l_shows_ipids) {
            l_line += ", IPID " + l_left.person.ipid;
        }
        if (!f_context.parts().players->clientsOfPerson(l_left.person.ipid, l_left.person.hwid).isEmpty()) {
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

void cmdUnban(CommandContext &f_context)
{
    const int l_ban_id = f_context.number("ban_id");
    const QList<int> l_entries = f_context.parts().database->entriesOfBan(l_ban_id);
    if (!f_context.parts().database->invalidateBan(l_ban_id)) {
        f_context.reply("Couldn't invalidate ban " + f_context.argument(0) + ", are you sure it exists?");
        return;
    }
    QString l_answer = "Successfully invalidated ban " + f_context.argument(0) + ".";
    if (l_entries.size() > 1) {
        l_answer += " It covered several computers, so these entries ended together: " + numbersAsText(l_entries) + ".";
    }
    f_context.reply(l_answer);
}

void cmdLiftSanction(CommandContext &f_context)
{
    const Person l_person = personArgument(f_context);
    const QString l_sanction = f_context.argument(1).toLower();
    const QList<DbManager::SanctionInfo> l_rows = f_context.parts().database->sanctionsForIdentity(l_person.ipid, l_person.hwid, 0);
    if (std::none_of(l_rows.begin(), l_rows.end(), [&](const DbManager::SanctionInfo &f_row) { return f_row.sanction == l_sanction; })) {
        f_context.reply("No stored \"" + l_sanction + "\" sanction for " + describePerson(l_person) + ".");
        return;
    }
    f_context.parts().moderation->removeSanction(l_person.ipid, l_sanction, l_person.hwid);
    f_context.reply("Lifted \"" + l_sanction + "\" from " + describePerson(l_person) + ".");
}

void cmdAbout(CommandContext &f_context)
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

bool applySanction(CommandContext &f_context, TargetPlayer &f_target, const QString &f_sanction_id, const QString &f_data)
{
    // Staff protection lives at administration time, the one spot that
    // covers block sanctions, text transforms and charcurse alike; only
    // super reaches past it.
    if (f_target.canPerform(akashi::permission::sanction_immune) && !f_context.canPerform(akashi::permission::super)) {
        f_context.reply("That player is protected from sanctions.");
        return false;
    }
    const QString l_moderator = moderatorFor(f_context, "moderator");
    const std::optional<QDateTime> l_until = f_context.has("until") ? std::optional(f_context.value("until").toDateTime()) : std::nullopt;
    // The issuer never sweeps themselves in by sharing an IP or machine
    // with the target; targeting their own id on purpose still works.
    akashi::ClientSession *l_exempt = nullptr;
    if (f_target.identity().session() != f_context.identity().session()) {
        l_exempt = f_context.identity().session();
    }
    f_context.parts().moderation->applySanction(f_target.ipid(), f_target.hwid(), f_sanction_id, l_moderator, l_until, f_data, l_exempt);
    if (l_until.has_value()) {
        f_context.reply("The sanction lifts itself " + l_until->toString("yyyy-MM-dd hh:mm") + ".");
    }
    return true;
}

void liftSanction(CommandContext &f_context, TargetPlayer &f_target, const QString &f_sanction_id)
{
    f_context.parts().moderation->removeSanction(f_target.ipid(), f_sanction_id);
}

akashi::ClientSession *targetSession(CommandContext &f_context, int f_argument_index)
{
    const auto l_target = f_context.resolveTarget(f_argument_index);
    return l_target ? l_target->identity().session() : nullptr;
}

void replyWith(CommandContext &f_context, const Outcome &f_outcome)
{
    if (!f_outcome.text.isEmpty()) {
        f_context.reply(f_outcome.text);
    }
}

void toggleSetting(CommandContext &f_context, const QString &f_setting, const QString &f_answer, const QString &f_on, const QString &f_off)
{
    const bool l_is_on = f_context.area()->settings().*areaSwitches().value(f_setting);
    const Outcome l_outcome = f_context.parts().area_actions->changeSetting(f_context.identity().actor(), f_context.areaId(), {f_setting, !l_is_on});
    if (l_outcome.is_done && !f_answer.isEmpty()) {
        f_context.reply(f_answer + (l_is_on ? f_off : f_on));
        return;
    }
    replyWith(f_context, l_outcome);
}

bool sanctionWithoutPlayer(CommandContext &f_context, const QString &f_sanction_id, bool f_lifts)
{
    const Person l_person = personArgument(f_context);
    if (l_person.client_id >= 0) {
        return false;
    }
    CoreModerationService &l_moderation = *f_context.parts().moderation;
    if (f_lifts) {
        l_moderation.removeSanction(l_person.ipid, f_sanction_id, l_person.hwid);
        f_context.reply("Lifted \"" + f_sanction_id + "\" from " + describePerson(l_person) + ".");
        return true;
    }
    // Sanctions are stored under the IPID.
    if (l_person.ipid.isEmpty()) {
        f_context.reply("Nobody with this hardware ID has been here since the server started. Use their IPID, or /ban.");
        return true;
    }
    const QList<akashi::ClientSession *> l_online = f_context.parts().players->clientsOfPerson(l_person.ipid, l_person.hwid);
    const bool l_is_protected = std::any_of(l_online.begin(), l_online.end(), [](const akashi::ClientSession *f_client) { return f_client->canPerform(akashi::permission::sanction_immune); });
    if (l_is_protected && !f_context.canPerform(akashi::permission::super)) {
        f_context.reply("That player is protected from sanctions.");
        return true;
    }
    const std::optional<QDateTime> l_until = f_context.has("until") ? std::optional(f_context.value("until").toDateTime()) : std::nullopt;
    const auto l_affected = l_moderation.applySanction(l_person.ipid, l_person.hwid, f_sanction_id, moderatorFor(f_context, "moderator"), l_until, {}, f_context.identity().session());
    f_context.reply("Put \"" + f_sanction_id + "\" on " + describePerson(l_person) + (l_until ? ", until " + l_until->toString("yyyy-MM-dd hh:mm") : QString()) +
                    (l_affected.isEmpty() ? ". It waits until they come back." : "."));
    return true;
}

void sanctionTarget(CommandContext &f_context, const QString &f_sanction_id, const QString &f_already, const QString &f_done, const QString &f_told)
{
    if (sanctionWithoutPlayer(f_context, f_sanction_id, false)) {
        return;
    }
    auto l_target = f_context.resolveTarget();
    if (!l_target) {
        return;
    }
    const bool l_was_sanctioned = l_target->hasSanction(f_sanction_id);
    if (!applySanction(f_context, *l_target, f_sanction_id)) {
        return;
    }
    if (l_was_sanctioned) {
        f_context.reply(f_already);
        return;
    }
    f_context.reply(f_done);
    l_target->reply(f_told + " " + randomEntry(f_context.parts().texts->reprimands));
}

void unsanctionTarget(CommandContext &f_context, const QString &f_sanction_id, const QString &f_not_sanctioned, const QString &f_done, const QString &f_told)
{
    if (sanctionWithoutPlayer(f_context, f_sanction_id, true)) {
        return;
    }
    auto l_target = f_context.resolveTarget();
    if (!l_target) {
        return;
    }
    const bool l_was_sanctioned = l_target->hasSanction(f_sanction_id);
    liftSanction(f_context, *l_target, f_sanction_id);
    if (!l_was_sanctioned) {
        f_context.reply(f_not_sanctioned);
        return;
    }
    f_context.reply(f_done);
    l_target->reply(f_told + " " + randomEntry(f_context.parts().texts->praises));
}

void cmdMute(CommandContext &f_context)
{
    sanctionTarget(f_context, akashi::sanction::muted, "That player is already muted!", "Muted player.", "You were muted by a moderator.");
}

void cmdUnmute(CommandContext &f_context)
{
    unsanctionTarget(f_context, akashi::sanction::muted, "That player is not muted!", "Unmuted player.", "You were unmuted by a moderator.");
}

void cmdOocMute(CommandContext &f_context)
{
    sanctionTarget(f_context, akashi::sanction::ooc_muted, "That player is already OOC muted!", "OOC muted player.", "You were OOC muted by a moderator.");
}

void cmdOocUnmute(CommandContext &f_context)
{
    unsanctionTarget(f_context, akashi::sanction::ooc_muted, "That player is not OOC muted!", "OOC unmuted player.", "You were OOC unmuted by a moderator.");
}

void cmdBlockWtce(CommandContext &f_context)
{
    sanctionTarget(f_context, akashi::sanction::wtce_blocked, "That player is already judge blocked!", "Revoked player's access to judge controls.", "A moderator revoked your judge controls access.");
}

void cmdUnblockWtce(CommandContext &f_context)
{
    unsanctionTarget(f_context, akashi::sanction::wtce_blocked, "That player is not judge blocked!", "Restored player's access to judge controls.", "A moderator restored your judge controls access.");
}

void cmdAllowBlankposting(CommandContext &f_context)
{
    toggleSetting(f_context, "blankposting_allowed");
}

void cmdBanInfo(CommandContext &f_context)
{
    const QString l_wanted = f_context.argument(0);
    QString l_type = f_context.text("type");
    static const QRegularExpression s_number(QStringLiteral("^[0-9]{1,6}$"));
    if (l_type == "auto") {
        l_type = s_number.match(l_wanted).hasMatch() ? "banid" : "player";
    }

    QList<DbManager::BanInfo> l_bans;
    if (l_type == "player" || l_type == "ipid") {
        QString l_error;
        const std::optional<Person> l_person = f_context.parts().moderation->findPerson(l_wanted, l_error);
        if (!l_person) {
            f_context.reply(l_error);
            return;
        }
        l_bans = f_context.parts().database->banInfo("ipid", l_person->ipid);
        if (!l_person->hwid.isEmpty()) {
            const QList<DbManager::BanInfo> l_by_hwid = f_context.parts().database->banInfo("hdid", l_person->hwid);
            for (const DbManager::BanInfo &l_ban : l_by_hwid) {
                if (std::none_of(l_bans.begin(), l_bans.end(), [&](const DbManager::BanInfo &f_other) { return f_other.id == l_ban.id; })) {
                    l_bans.append(l_ban);
                }
            }
        }
    }
    else {
        l_bans = f_context.parts().database->banInfo(l_type, l_wanted);
    }

    QStringList l_ban_info{"Ban Info for " + l_wanted, "-----"};
    for (const DbManager::BanInfo &l_ban : std::as_const(l_bans)) {
        describeBan(l_ban_info, l_ban);
    }
    if (l_bans.isEmpty()) {
        l_ban_info.append(l_type == "banid" ? "There is no ban with this number. For a player type /baninfo " + l_wanted + " player." : QString("No bans."));
    }
    f_context.reply(l_ban_info.join("\n"));
}

void cmdReload(CommandContext &f_context)
{
    f_context.server()->reloadSettings();
    f_context.reply("Reloaded configurations");
}

void cmdForceNointPres(CommandContext &f_context)
{
    toggleSetting(f_context, "force_immediate", "Forced immediate text processing in this area is now ", "on.", "off.");
}

void cmdAllowIniswap(CommandContext &f_context)
{
    toggleSetting(f_context, "iniswap_allowed", "Iniswapping in this area is now ", "allowed.", "disallowed.");
}

void cmdPermitSaving(CommandContext &f_context)
{
    // The old per-session flag is a real person-scope grant now: it
    // covers every window the person owns and reads back through the
    // same resolution as any other permission.
    if (auto l_target = f_context.resolveTarget()) {
        f_context.parts().permissions->addGrant(
            {akashi::permission::save_testimony, akashi::Audience::person(l_target->ipid()), akashi::GrantScope::Server, -1, QStringLiteral("command")});
        f_context.reply("Testimony saving has been enabled for client " + QString::number(l_target->identityId()));
    }
}

// The /kick_uid door: one client only; the act itself is the server's
// kick verb, so unlike before this door leaves a log entry like /kick.
void cmdKickUid(CommandContext &f_context)
{
    const QString l_reason = f_context.text("reason");

    if (auto l_target = f_context.resolveTarget()) {
        const QString l_moderator = moderatorFor(f_context, "Moderator");
        f_context.parts().moderation->kickClients({l_target->identity().session()}, l_target->ipid(), l_reason, l_moderator);
        f_context.reply("Kicked client with UID " + f_context.argument(0) + " for reason: " + l_reason);
    }
}

void cmdUpdateBan(CommandContext &f_context)
{
    const int l_ban_id = f_context.number("ban_id");
    const QString l_field = f_context.text("field");
    QVariant l_updated_info = f_context.value("value");
    if (l_field == "duration") {
        const std::optional<qint64> l_duration_seconds = banDuration(f_context, f_context.text("value"));
        if (!l_duration_seconds) {
            return;
        }
        l_updated_info = QVariant(*l_duration_seconds);
    }
    const QList<int> l_entries = f_context.parts().database->entriesOfBan(l_ban_id);
    bool l_is_done = !l_entries.isEmpty();
    for (const int l_entry : l_entries) {
        l_is_done = f_context.parts().database->updateBan(l_entry, l_field, l_updated_info) && l_is_done;
    }
    if (!l_is_done) {
        f_context.reply("There was an error updating the ban. Please confirm the ban ID is valid.");
        return;
    }
    f_context.reply("Ban updated.");
}

void cmdNotice(CommandContext &f_context)
{
    sendNotice(f_context, f_context.arguments().join(" "));
}

void cmdNoticeG(CommandContext &f_context)
{
    sendNotice(f_context, f_context.arguments().join(" "), true);
}

void cmdKickOther(CommandContext &f_context)
{
    // The address alone could be a whole school, and a client makes up its
    // hardware id. Only both together are the same person.
    int l_kicked = 0;
    const QList<akashi::ClientSession *> l_clients = f_context.parts().players->sessionsByIpid(f_context.ipid());
    for (akashi::ClientSession *l_client : l_clients) {
        if (l_client != f_context.identity().session() && l_client->hwid() == f_context.hwid()) {
            l_client->closeSocket();
            ++l_kicked;
        }
    }
    f_context.reply("Kicked " + QString::number(l_kicked) + " multiclients from the server.");
}

void registerModerationCommands(CommandService &f_registry)
{
    f_registry.registerCommand(
        {.name = QStringLiteral("ban"), .permissions = {akashi::permission::ban}, .description = QStringLiteral("Bans a person with all of their clients, also when they have left."), .arguments = {Argument::of("person", "person"), Argument::text("duration").meaning("a time span like 1d12h, or perma"), Argument::rest("reason")}},
        cmdBan, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("kick"), .permissions = {akashi::permission::kick}, .description = QStringLiteral("Kicks all clients of a person."), .arguments = {Argument::of("person", "person"), Argument::rest("reason")}},
        cmdKick, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("mods"), .permissions = {akashi::permission::info_mods}, .description = QStringLiteral("Lists currently logged-in moderators.")},
        cmdMods, QStringLiteral("core"));

    {
        // /why mirrors the resolution pipeline: the self form is open to
        // every player, the target form is staff visibility.
        CommandSpec l_why;
        l_why.name = QStringLiteral("why");
        l_why.usage = QStringLiteral("/why [id] <permission|command>");
        l_why.description = QStringLiteral("Explains why you (or another player) can or cannot do something here.");
        l_why.variants = {
            {.id = QStringLiteral("self"), .min_args = 1, .max_args = 1, .permissions = {akashi::permission::info_why}, .usage = QStringLiteral("/why <permission|command>"), .description = QStringLiteral("Asks about yourself."), .handler = cmdWhy},
            {.id = QStringLiteral("target"), .min_args = 2, .max_args = 2, .permissions = {akashi::permission::see_staff_presence}, .usage = QStringLiteral("/why <id> <permission|command>"), .description = QStringLiteral("Asks about another player."), .handler = cmdWhy},
        };
        f_registry.registerCommand(l_why, QStringLiteral("core"));
    }

    f_registry.registerCommand(
        {.name = QStringLiteral("dumpgrants"), .aliases = {QStringLiteral("dump_grants")}, .permissions = {akashi::permission::see_ipids}, .description = QStringLiteral("Lists every stored grant with its audience and owner tag.")},
        cmdDumpGrants, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("commands"), .permissions = {akashi::permission::info_commands}, .description = QStringLiteral("Lists all commands available to you.")},
        cmdCommands, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("help"), .permissions = {akashi::permission::info_help}, .description = QStringLiteral("Displays help for a command."), .arguments = {Argument::text("command").meaning("the name of a command, or all").orNothing()}},
        cmdHelp, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("motd"), .permissions = {akashi::permission::info_motd}, .description = QStringLiteral("Displays the Message of the Day.")},
        cmdMotd, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("set_motd"), .aliases = {QStringLiteral("setmotd")}, .permissions = {akashi::permission::motd}, .description = QStringLiteral("Sets the Message of the Day."), .arguments = {Argument::rest("message")}},
        cmdSetMotd, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("bans"), .permissions = {akashi::permission::ban}, .description = QStringLiteral("Lists the last 5 bans.")},
        cmdBans, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("left"), .permissions = {akashi::permission::kick, akashi::permission::ban, akashi::permission::sanction_mute}, .description = QStringLiteral("Lists who left lately, with a number to ban or mute them by."), .arguments = {Argument::rest("search").orNothing()}},
        cmdLeft, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("unban"), .permissions = {akashi::permission::ban}, .description = QStringLiteral("Invalidates a ban by its ID."), .arguments = {Argument::number("ban_id")}},
        cmdUnban, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("lift_sanction"), .aliases = {QStringLiteral("liftsanction")}, .permissions = {akashi::permission::sanction_mute, akashi::permission::sanction_ooc_mute, akashi::permission::sanction_block_dj, akashi::permission::sanction_block_wtce, akashi::permission::sanction_gimp, akashi::permission::sanction_disemvowel, akashi::permission::sanction_shake, akashi::permission::sanction_medieval, akashi::permission::sanction_charcurse}, .description = QStringLiteral("Lifts a stored sanction by IPID, whether the person is online or not."), .arguments = {Argument::of("person", "person"), Argument::text("sanction")}},
        cmdLiftSanction, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("about"), .permissions = {akashi::permission::info_about}, .description = QStringLiteral("Shows who made the server and its plugins; a plugin id shows that one alone."), .arguments = {Argument::text("plugin").orNothing()}},
        cmdAbout, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("mute"), .permissions = {akashi::permission::sanction_mute}, .description = QStringLiteral("Mutes a client, until a time like 1d12h, friday or 01.01.2028 18:00 if one is given."), .arguments = {Argument::of("person", "person"), Argument::of("until", "until").toTheEnd().orNothing()}},
        cmdMute, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("unmute"), .permissions = {akashi::permission::sanction_mute}, .description = QStringLiteral("Unmutes a client."), .arguments = {Argument::of("person", "person")}},
        cmdUnmute, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("ooc_mute"), .aliases = {QStringLiteral("mute_ooc"), QStringLiteral("oocmute")}, .permissions = {akashi::permission::sanction_ooc_mute}, .description = QStringLiteral("OOC-mutes a client, until a time like 1d12h, friday or 01.01.2028 18:00 if one is given."), .arguments = {Argument::of("person", "person"), Argument::of("until", "until").toTheEnd().orNothing()}},
        cmdOocMute, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("ooc_unmute"), .aliases = {QStringLiteral("unmute_ooc"), QStringLiteral("oocunmute")}, .permissions = {akashi::permission::sanction_ooc_mute}, .description = QStringLiteral("OOC-unmutes a client."), .arguments = {Argument::of("person", "person")}},
        cmdOocUnmute, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("block_wtce"), .aliases = {QStringLiteral("blockwtce")}, .permissions = {akashi::permission::sanction_block_wtce}, .description = QStringLiteral("Blocks a client from using judge controls, until a time like 1d12h if one is given."), .arguments = {Argument::of("person", "person"), Argument::of("until", "until").toTheEnd().orNothing()}},
        cmdBlockWtce, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("unblock_wtce"), .aliases = {QStringLiteral("unblockwtce")}, .permissions = {akashi::permission::sanction_block_wtce}, .description = QStringLiteral("Restores a client's judge controls."), .arguments = {Argument::of("person", "person")}},
        cmdUnblockWtce, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("allow_blankposting"), .aliases = {QStringLiteral("allowblankposting")}, .permissions = {akashi::permission::chat_moderator}, .description = QStringLiteral("Toggles blankposting in the area.")},
        cmdAllowBlankposting, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("baninfo"), .permissions = {akashi::permission::ban}, .description = QStringLiteral("Looks up a ban by its number, or the bans of a person."), .arguments = {Argument::text("id"), Argument::choice("type", {"auto", "banid", "player", "ipid", "hdid"}).defaultsTo("auto")}},
        cmdBanInfo, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("reload"), .permissions = {akashi::permission::super}, .description = QStringLiteral("Reloads server configuration.")},
        cmdReload, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("force_noint_pres"), .aliases = {QStringLiteral("forceimmediate")}, .permissions = {akashi::permission::cm_force_noint_pres}, .description = QStringLiteral("Toggles forced immediate text processing.")},
        cmdForceNointPres, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("allow_iniswap"), .aliases = {QStringLiteral("allowiniswap")}, .permissions = {akashi::permission::cm_allow_iniswap}, .description = QStringLiteral("Toggles iniswap permission in the area.")},
        cmdAllowIniswap, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("permitsaving"), .permissions = {akashi::permission::chat_moderator}, .description = QStringLiteral("Grants a client permission to save testimony."), .arguments = {Argument::of("person", "person")}},
        cmdPermitSaving, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("kick_uid"), .aliases = {QStringLiteral("kickuid")}, .permissions = {akashi::permission::kick}, .description = QStringLiteral("Kicks a single client by UID."), .arguments = {Argument::of("person", "person"), Argument::rest("reason")}},
        cmdKickUid, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("update_ban"), .aliases = {QStringLiteral("updateban")}, .permissions = {akashi::permission::ban}, .description = QStringLiteral("Updates a ban's duration or reason."), .arguments = {Argument::number("ban_id"), Argument::choice("field", {"duration", "reason"}), Argument::rest("value")}},
        cmdUpdateBan, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("notice"), .permissions = {akashi::permission::send_notice}, .description = QStringLiteral("Sends a notice to the area."), .arguments = {Argument::rest("message")}},
        cmdNotice, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("noticeg"), .permissions = {akashi::permission::send_notice}, .description = QStringLiteral("Sends a server-wide notice."), .arguments = {Argument::rest("message")}},
        cmdNoticeG, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("kick_other"), .aliases = {QStringLiteral("kickother")}, .permissions = {akashi::permission::user}, .description = QStringLiteral("Kicks your other connected clients.")},
        cmdKickOther, QStringLiteral("core"));
}

} // namespace akashi::commands
