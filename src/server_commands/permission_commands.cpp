#include "server_commands/permission_commands.h"

#include "akashi/command_context.h"
#include "akashi/command_spec.h"
#include "akashi/permissions.h"
#include "commands/command_registry.h"
#include "core/client_identity.h"
#include "core/moderation_service.h"
#include "core/permission_registry.h"
#include "core/permission_setup.h"
#include "core/player_directory.h"
#include "world/area.h"
#include "world/world.h"

#include <functional>
#include <utility>

namespace akashi::commands {

PermissionCommands::PermissionCommands(const PlayerDirectory &f_players, World &f_world, AclRolesHandler &f_roles, const CommandRegistry &f_commands, PermissionRegistry &f_permissions, PermissionSetup &f_permission_setup) :
    m_players(f_players),
    m_world(f_world),
    m_roles(f_roles),
    m_commands(f_commands),
    m_permissions(f_permissions),
    m_permission_setup(f_permission_setup)
{}

// One contribution phrased for a player. A personal grant is reported as
// existing, never by the identity behind it - /why must not become
// alt-linkage reconnaissance.
QString PermissionCommands::describeContribution(CommandContext &f_context, const akashi::Contribution &f_contribution)
{
    switch (f_contribution.kind) {
    case akashi::Contribution::Kind::Role:
    {
        // The keyring an area's owners wear reads as what it is rather
        // than as a role id nobody logs into.
        if (f_contribution.id == QStringLiteral("@cm"))
            return QStringLiteral("being CM in this area");
        const bool l_super = m_roles.roleById(f_contribution.id).canPerform(akashi::permission::super);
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
QString PermissionCommands::whyLine(CommandContext &f_context, const ClientIdentity *f_subject, const QString &f_permission)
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
    const int l_area_count = m_world.areaCount();
    for (int i = 0; i < l_area_count; i++) {
        if (i == f_subject->areaId())
            continue;
        if (f_subject->canPerformIn(f_permission, i)) {
            l_open_count++;
            if (l_open.size() < 3)
                l_open << m_world.areaName(i);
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

void PermissionCommands::cmdWhy(CommandContext &f_context)
{
    // The two-argument form asks about another player.
    const ClientIdentity *l_subject = &f_context.identity();
    QString l_query = f_context.argument(0);
    if (f_context.argc() == 2) {
        const auto l_target = f_context.resolveTarget();
        if (!l_target) {
            return;
        }
        l_subject = m_players.identityById(l_target->identityId());
        l_query = f_context.argument(1);
    }
    l_query = l_query.toLower();
    if (l_query.startsWith(QLatin1Char('/')))
        l_query.remove(0, 1);

    QStringList l_lines;
    const CommandRegistry *l_registry = &m_commands;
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
    else if (m_permissions.isRegistered(l_query)) {
        l_lines << whyLine(f_context, l_subject, l_query);
    }
    else {
        f_context.reply("There is no command or permission named \"" + l_query + "\".");
        return;
    }
    f_context.reply(l_lines.join("\n"));
}

void PermissionCommands::cmdDumpGrants(CommandContext &f_context)
{
    // One store, so the dump is one sorted list; each row says which
    // place it stands in. Behind see_ipids, so person keys print in the
    // clear like the rest of the moderation surface.
    QStringList l_lines;
    l_lines << "== Stored grants ==";
    const QList<akashi::Grant> l_grants = m_permissions.grants();
    for (const akashi::Grant &l_grant : l_grants)
        l_lines << "  " + akashi::describeGrant(l_grant, m_permission_setup.placeName(l_grant));
    l_lines << "Roles worn here and live offers (ownership, the area's lock) resolve per query and are not listed.";
    f_context.reply(l_lines.join("\n"));
}

void PermissionCommands::cmdPermitSaving(CommandContext &f_context)
{
    // The old per-session flag is a real person-scope grant now: it
    // covers every window the person owns and reads back through the
    // same resolution as any other permission.
    if (auto l_target = f_context.resolveTarget()) {
        m_permissions.addGrant(
            {akashi::permission::save_testimony, akashi::Audience::person(l_target->ipid()), akashi::GrantScope::Server, -1, QStringLiteral("command")});
        f_context.reply("Testimony saving has been enabled for client " + QString::number(l_target->identityId()));
    }
}

void PermissionCommands::registerIn(CommandRegistry &f_registry)
{
    {
        // /why mirrors the resolution pipeline: the self form is open to
        // every player, the target form is staff visibility.
        CommandSpec l_why;
        l_why.name = QStringLiteral("why");
        l_why.usage = QStringLiteral("/why [id] <permission|command>");
        l_why.description = QStringLiteral("Explains why you (or another player) can or cannot do something here.");
        const Argument l_what = Argument::text("what").from("command").meaning("a permission or a command");
        l_why.variants = {
            {.id = QStringLiteral("self"), .permissions = {akashi::permission::info_why}, .description = QStringLiteral("Asks about yourself."), .handler = std::bind_front(&PermissionCommands::cmdWhy, this), .arguments = {l_what}},
            {.id = QStringLiteral("target"), .permissions = {akashi::permission::see_staff_presence}, .description = QStringLiteral("Asks about another player."), .handler = std::bind_front(&PermissionCommands::cmdWhy, this), .arguments = {Argument::text("id").from("person").meaning("the ID of a player"), l_what}},
        };
        f_registry.registerCommand(l_why, QStringLiteral("core"));
    }

    f_registry.registerCommand(
        {.name = QStringLiteral("dumpgrants"), .aliases = {QStringLiteral("dump_grants")}, .permissions = {akashi::permission::see_ipids}, .description = QStringLiteral("Lists every stored grant with its audience and owner tag.")},
        std::bind_front(&PermissionCommands::cmdDumpGrants, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("permitsaving"), .permissions = {akashi::permission::chat_moderator}, .description = QStringLiteral("Grants a client permission to save testimony."), .arguments = {Argument::of("person", "person")}},
        std::bind_front(&PermissionCommands::cmdPermitSaving, this), QStringLiteral("core"));
}

} // namespace akashi::commands
