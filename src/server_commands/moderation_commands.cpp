#include "server_commands/moderation_commands.h"

#include "akashi/command_context.h"
#include "akashi/command_spec.h"
#include "core/actions.h"
#include "core/client_session.h"
#include "core/command_service.h"
#include "core/db_manager.h"
#include "core/moderation_service.h"
#include "core/permission_registry.h"
#include "core/scheduler.h"
#include "core/server_context.h"
#include "core/server_settings.h"
#include "plugins/plugin_manager.h"
#include "plugins/service_registry.h"
#include "protocol/ao2/chat.h"
#include "shared/text.h"
#include "world/area.h"
#include "world/floor.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QSet>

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

static void sendNotice(CommandContext &f_context, const QString &f_notice, bool f_global = false)
{
    QString l_message = "A moderator sent this ";
    if (f_global)
        l_message += "server-wide ";
    l_message += "notice:\n\n" + f_notice;
    f_context.replyToArea(l_message);
    const akashi::Packet l_packet = ao2::NoticeToClient{.message = l_message}.write();
    if (f_global)
        f_context.server()->broadcast(l_packet);
    else
        f_context.server()->broadcast(l_packet, f_context.areaId());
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

    QString l_moderator;
    switch (f_context.server()->authType()) {
    case AuthType::SIMPLE:
        l_moderator = "moderator";
        break;
    case AuthType::ADVANCED:
        l_moderator = f_context.moderatorName();
        break;
    }

    const QString l_ipid = f_context.argument(0);
    const auto l_result = f_context.server()->moderation()->banPlayers(
        l_ipid, *l_duration_seconds, l_args_str, l_moderator, QStringLiteral("Permanently."),
        [&l_args_str](int f_ban_id, const QString &f_until) {
            return l_args_str + "\nID: " + QString::number(f_ban_id) + "\nUntil: " + f_until;
        });

    if (!l_result.saved) {
        f_context.reply("The ban could not be saved, so they can come back. The server log says why.");
        return;
    }
    if (l_result.clients_kicked == 0) {
        f_context.reply("Banned " + l_ipid + " for reason: " + l_args_str);
        return;
    }
    f_context.reply("Banned user with ipid " + l_ipid + " for reason: " + l_args_str);
    if (l_result.clients_kicked > 1)
        f_context.reply("Kicked " + QString::number(l_result.clients_kicked) + " clients with matching ipids.");
}

// The /kick door: everyone on the IPID; the act itself is the server's
// kick verb.
void cmdKick(CommandContext &f_context)
{
    QString l_target_ipid = f_context.argument(0);
    const QString l_reason = f_context.text("reason");

    const QList<akashi::ClientSession *> l_targets = f_context.server()->clientsByIpid(l_target_ipid);
    if (l_targets.isEmpty()) {
        f_context.reply("User with ipid not found!");
        return;
    }
    const QString l_moderator = f_context.server()->authType() == AuthType::ADVANCED
                                    ? f_context.moderatorName()
                                    : QStringLiteral("Moderator");
    f_context.server()->moderation()->kickClients(l_targets, l_target_ipid, l_reason, l_moderator);
    f_context.reply("Kicked " + QString::number(l_targets.size()) + " client(s) with ipid " + l_target_ipid + " for reason: " + l_reason);
}

void cmdMods(CommandContext &f_context)
{
    // Everyone may see who is around to ask for help; the where-and-as-
    // whom detail is a staff radar that lets an abuser time their
    // behavior to where staff aren't, so it stays with staff.
    const bool l_staff_radar = f_context.canPerform(akashi::permission::see_staff_presence);
    QStringList l_entries;
    int l_online_count = 0;
    const QVector<akashi::ClientSession *> l_clients = f_context.server()->clients();
    for (akashi::ClientSession *l_client : l_clients) {
        if (l_client->isAuthenticated()) {
            l_entries << "---";
            if (f_context.server()->authType() != AuthType::SIMPLE) {
                l_entries << "Moderator: " + l_client->moderatorName();
            }
            l_entries << "OOC name: " + l_client->name();
            l_entries << "ID: " + QString::number(l_client->clientId());
            if (l_staff_radar) {
                if (f_context.server()->authType() != AuthType::SIMPLE) {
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
    const int l_area_count = f_context.server()->areaCount();
    for (int i = 0; i < l_area_count; i++) {
        if (i == f_context.areaId())
            continue;
        if (f_registry->canUse(f_name, [&f_context, i](const QString &f_permission) { return f_context.canPerformIn(f_permission, i); })) {
            l_open_count++;
            if (l_open.size() < 3)
                l_open << f_context.server()->areaName(i);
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
    CommandService *l_registry = f_context.server()->commandRegistry();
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
    CommandService *l_registry = f_context.server()->commandRegistry();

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
        const bool l_super = f_context.server()->aclRolesHandler()->roleById(f_contribution.id).canPerform(akashi::permission::super);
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
static QString whyLine(CommandContext &f_context, akashi::ClientSession *f_subject, const QString &f_permission)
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
    const int l_area_count = f_context.server()->areaCount();
    for (int i = 0; i < l_area_count; i++) {
        if (i == f_subject->areaId())
            continue;
        if (f_subject->canPerformIn(f_permission, i)) {
            l_open_count++;
            if (l_open.size() < 3)
                l_open << f_context.server()->areaName(i);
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
    akashi::ClientSession *l_subject = f_context.server()->clientById(f_context.clientId());
    QString l_query = f_context.argument(0);
    if (f_context.argc() == 2) {
        const auto l_target_id = f_context.argumentAsInt(0);
        akashi::ClientSession *l_target = l_target_id ? f_context.server()->clientById(*l_target_id) : nullptr;
        if (!l_target) {
            f_context.reply("No client with that ID found.");
            return;
        }
        l_subject = l_target;
        l_query = f_context.argument(1);
    }
    if (!l_subject) {
        return;
    }
    l_query = l_query.toLower();
    if (l_query.startsWith(QLatin1Char('/')))
        l_query.remove(0, 1);

    QStringList l_lines;
    CommandService *l_registry = f_context.server()->commandRegistry();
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
    else if (f_context.server()->permissionRegistry()->isRegistered(l_query)) {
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
    const QList<akashi::Grant> l_grants = f_context.server()->permissionRegistry()->grants();
    for (const akashi::Grant &l_grant : l_grants)
        l_lines << "  " + akashi::describeGrant(l_grant, f_context.server()->placeName(l_grant));
    l_lines << "Roles worn here and live offers (ownership, the area's lock) resolve per query and are not listed.";
    f_context.reply(l_lines.join("\n"));
}

void cmdMotd(CommandContext &f_context)
{
    f_context.reply("=== MOTD ===\r\n" + f_context.server()->serverSettings()->motd() + "\r\n=============");
}

void cmdSetMotd(CommandContext &f_context)
{
    QString l_motd = f_context.arguments().join(" ");
    f_context.server()->setMotd(l_motd);
    f_context.reply("MOTD has been changed.");
}

void cmdBans(CommandContext &f_context)
{
    QStringList l_recent_bans;
    l_recent_bans << "Last 5 bans:";
    l_recent_bans << "-----";
    const QList<DbManager::BanInfo> l_bans_list = f_context.server()->databaseManager()->recentBans();
    for (const DbManager::BanInfo &l_ban : l_bans_list) {
        describeBan(l_recent_bans, l_ban);
    }
    f_context.reply(l_recent_bans.join("\n"));
}

void cmdUnban(CommandContext &f_context)
{
    const int l_target_ban = f_context.number("ban_id");
    if (f_context.server()->databaseManager()->invalidateBan(l_target_ban))
        f_context.reply("Successfully invalidated ban " + f_context.argument(0) + ".");
    else
        f_context.reply("Couldn't invalidate ban " + f_context.argument(0) + ", are you sure it exists?");
}

void cmdLiftSanction(CommandContext &f_context)
{
    const QString l_ipid = f_context.argument(0);
    const QString l_sanction = f_context.argument(1).toLower();
    if (!f_context.server()->databaseManager()->sanctionRow(l_ipid, l_sanction).has_value()) {
        f_context.reply("No stored \"" + l_sanction + "\" sanction for that IPID.");
        return;
    }
    f_context.server()->moderation()->removeSanction(l_ipid, l_sanction);
    f_context.reply("Lifted \"" + l_sanction + "\" from " + l_ipid + ".");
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
    const QString l_moderator = f_context.server()->authType() == AuthType::ADVANCED
                                    ? f_context.moderatorName()
                                    : QStringLiteral("moderator");
    const std::optional<QDateTime> l_until = f_context.has("until") ? std::optional(f_context.value("until").toDateTime()) : std::nullopt;
    // The issuer never sweeps themselves in by sharing an IP or machine
    // with the target; targeting their own id on purpose still works.
    akashi::ClientSession *l_exempt = nullptr;
    if (f_target.clientId() != f_context.clientId()) {
        l_exempt = f_context.server()->clientById(f_context.clientId());
    }
    f_context.server()->moderation()->applySanction(f_target.ipid(), f_target.hwid(), f_sanction_id, l_moderator, l_until, f_data, l_exempt);
    if (l_until.has_value()) {
        f_context.reply("The sanction lifts itself " + l_until->toString("yyyy-MM-dd hh:mm") + ".");
    }
    return true;
}

void liftSanction(CommandContext &f_context, TargetPlayer &f_target, const QString &f_sanction_id)
{
    f_context.server()->moderation()->removeSanction(f_target.ipid(), f_sanction_id);
}

akashi::ClientSession *targetClient(CommandContext &f_context, int f_argument_index)
{
    const auto l_target = f_context.resolveTarget(f_argument_index);
    return l_target ? f_context.server()->clientById(l_target->clientId()) : nullptr;
}

Actor actorOf(CommandContext &f_context)
{
    const ClientSession *l_client = f_context.server()->clientById(f_context.clientId());
    return l_client ? l_client->actor() : Actor{.client_id = f_context.clientId()};
}

void replyWith(CommandContext &f_context, const Outcome &f_outcome)
{
    if (!f_outcome.text.isEmpty()) {
        f_context.reply(f_outcome.text);
    }
}

void sanctionTarget(CommandContext &f_context, const QString &f_sanction_id, const QString &f_already, const QString &f_done, const QString &f_told)
{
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
    l_target->reply(f_told + " " + f_context.server()->randomReprimand());
}

void unsanctionTarget(CommandContext &f_context, const QString &f_sanction_id, const QString &f_not_sanctioned, const QString &f_done, const QString &f_told)
{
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
    l_target->reply(f_told + " " + f_context.server()->randomPraise());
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
    akashi::Area *l_area = f_context.server()->areaById(f_context.areaId());
    l_area->toggleBlankposting();
    if (l_area->isBlankpostingAllowed() == false) {
        f_context.replyToArea(f_context.name() + " has set blankposting in the area to forbidden.");
    }
    else {
        f_context.replyToArea(f_context.name() + " has set blankposting in the area to allowed.");
    }
}

void cmdBanInfo(CommandContext &f_context)
{
    QStringList l_ban_info;
    l_ban_info << ("Ban Info for " + f_context.argument(0));
    l_ban_info << "-----";
    const QString l_lookup_type = f_context.text("type");
    QString l_id = f_context.argument(0);
    const QList<DbManager::BanInfo> l_bans = f_context.server()->databaseManager()->banInfo(l_lookup_type, l_id);
    for (const DbManager::BanInfo &l_ban : l_bans) {
        describeBan(l_ban_info, l_ban);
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
    akashi::Area *l_area = f_context.server()->areaById(f_context.areaId());
    l_area->toggleImmediate();
    QString l_state = l_area->forceImmediate() ? "on." : "off.";
    f_context.reply("Forced immediate text processing in this area is now " + l_state);
}

void cmdAllowIniswap(CommandContext &f_context)
{
    akashi::Area *l_area = f_context.server()->areaById(f_context.areaId());
    l_area->toggleIniswap();
    QString state = l_area->isIniswapAllowed() ? "allowed." : "disallowed.";
    f_context.reply("Iniswapping in this area is now " + state);
}

void cmdPermitSaving(CommandContext &f_context)
{
    // The old per-session flag is a real person-scope grant now: it
    // covers every window the person owns and reads back through the
    // same resolution as any other permission.
    if (auto l_target = f_context.resolveTarget()) {
        f_context.server()->permissionRegistry()->addGrant(
            {akashi::permission::save_testimony, akashi::Audience::person(l_target->ipid()), akashi::GrantScope::Server, -1, QStringLiteral("command")});
        f_context.reply("Testimony saving has been enabled for client " + QString::number(l_target->clientId()));
    }
}

// The /kick_uid door: one client only; the act itself is the server's
// kick verb, so unlike before this door leaves a log entry like /kick.
void cmdKickUid(CommandContext &f_context)
{
    const QString l_reason = f_context.text("reason");

    if (auto l_target = f_context.resolveTarget()) {
        const QString l_moderator = f_context.server()->authType() == AuthType::ADVANCED
                                        ? f_context.moderatorName()
                                        : QStringLiteral("Moderator");
        f_context.server()->moderation()->kickClients({f_context.server()->clientById(l_target->clientId())}, l_target->ipid(), l_reason, l_moderator);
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
    if (!f_context.server()->databaseManager()->updateBan(l_ban_id, l_field, l_updated_info)) {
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
    int l_kick_counter = 0;

    QList<akashi::ClientSession *> l_target_clients;
    const QList<akashi::ClientSession *> l_targets_hwid = f_context.server()->clientsByHwid(f_context.hwid());
    l_target_clients = f_context.server()->clientsByIpid(f_context.ipid());

    for (akashi::ClientSession *l_target_candidate : std::as_const(l_targets_hwid)) {
        if (!l_target_clients.contains(l_target_candidate)) {
            l_target_clients.append(l_target_candidate);
        }
    }

    QMutableListIterator<akashi::ClientSession *> it(l_target_clients);
    while (it.hasNext()) {
        if (it.next()->clientId() == f_context.clientId()) {
            it.remove();
        }
    }

    for (akashi::ClientSession *l_target_client : std::as_const(l_target_clients)) {
        l_target_client->closeSocket();
        l_kick_counter++;
    }
    f_context.reply("Kicked " + QString::number(l_kick_counter) + " multiclients from the server.");
}

void registerModerationCommands(CommandService &f_registry)
{
    f_registry.registerCommand(
        {.name = QStringLiteral("ban"), .permissions = {akashi::permission::ban}, .description = QStringLiteral("Bans a client by IPID."), .arguments = {Argument::text("ipid"), Argument::text("duration").meaning("a time span like 1d12h, or perma"), Argument::rest("reason")}},
        cmdBan, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("kick"), .permissions = {akashi::permission::kick}, .description = QStringLiteral("Kicks all clients with the given IPID."), .arguments = {Argument::text("ipid"), Argument::rest("reason")}},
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
        {.name = QStringLiteral("unban"), .permissions = {akashi::permission::ban}, .description = QStringLiteral("Invalidates a ban by its ID."), .arguments = {Argument::number("ban_id")}},
        cmdUnban, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("lift_sanction"), .aliases = {QStringLiteral("liftsanction")}, .permissions = {akashi::permission::sanction_mute, akashi::permission::sanction_ooc_mute, akashi::permission::sanction_block_dj, akashi::permission::sanction_block_wtce, akashi::permission::sanction_gimp, akashi::permission::sanction_disemvowel, akashi::permission::sanction_shake, akashi::permission::sanction_medieval, akashi::permission::sanction_charcurse}, .description = QStringLiteral("Lifts a stored sanction by IPID, whether the person is online or not."), .arguments = {Argument::text("ipid"), Argument::text("sanction")}},
        cmdLiftSanction, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("about"), .permissions = {akashi::permission::info_about}, .description = QStringLiteral("Shows who made the server and its plugins; a plugin id shows that one alone."), .arguments = {Argument::text("plugin").orNothing()}},
        cmdAbout, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("mute"), .permissions = {akashi::permission::sanction_mute}, .description = QStringLiteral("Mutes a client, until a time like 1d12h, friday or 01.01.2028 18:00 if one is given."), .arguments = {Argument::of("player", "id"), Argument::of("until", "until").toTheEnd().orNothing()}},
        cmdMute, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("unmute"), .permissions = {akashi::permission::sanction_mute}, .description = QStringLiteral("Unmutes a client."), .arguments = {Argument::of("player", "id")}},
        cmdUnmute, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("ooc_mute"), .aliases = {QStringLiteral("mute_ooc"), QStringLiteral("oocmute")}, .permissions = {akashi::permission::sanction_ooc_mute}, .description = QStringLiteral("OOC-mutes a client, until a time like 1d12h, friday or 01.01.2028 18:00 if one is given."), .arguments = {Argument::of("player", "id"), Argument::of("until", "until").toTheEnd().orNothing()}},
        cmdOocMute, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("ooc_unmute"), .aliases = {QStringLiteral("unmute_ooc"), QStringLiteral("oocunmute")}, .permissions = {akashi::permission::sanction_ooc_mute}, .description = QStringLiteral("OOC-unmutes a client."), .arguments = {Argument::of("player", "id")}},
        cmdOocUnmute, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("block_wtce"), .aliases = {QStringLiteral("blockwtce")}, .permissions = {akashi::permission::sanction_block_wtce}, .description = QStringLiteral("Blocks a client from using judge controls, until a time like 1d12h if one is given."), .arguments = {Argument::of("player", "id"), Argument::of("until", "until").toTheEnd().orNothing()}},
        cmdBlockWtce, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("unblock_wtce"), .aliases = {QStringLiteral("unblockwtce")}, .permissions = {akashi::permission::sanction_block_wtce}, .description = QStringLiteral("Restores a client's judge controls."), .arguments = {Argument::of("player", "id")}},
        cmdUnblockWtce, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("allow_blankposting"), .aliases = {QStringLiteral("allowblankposting")}, .permissions = {akashi::permission::chat_moderator}, .description = QStringLiteral("Toggles blankposting in the area.")},
        cmdAllowBlankposting, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("baninfo"), .permissions = {akashi::permission::ban}, .description = QStringLiteral("Looks up ban info."), .arguments = {Argument::text("id"), Argument::choice("type", {"banid", "ipid", "hdid"}).defaultsTo("banid")}},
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
        {.name = QStringLiteral("permitsaving"), .permissions = {akashi::permission::chat_moderator}, .description = QStringLiteral("Grants a client permission to save testimony."), .arguments = {Argument::of("player", "id")}},
        cmdPermitSaving, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("kick_uid"), .aliases = {QStringLiteral("kickuid")}, .permissions = {akashi::permission::kick}, .description = QStringLiteral("Kicks a single client by UID."), .arguments = {Argument::of("player", "id"), Argument::rest("reason")}},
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
