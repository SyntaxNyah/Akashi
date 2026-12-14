#include "server_commands/help_commands.h"

#include "akashi/command_context.h"
#include "akashi/command_spec.h"
#include "akashi/permissions.h"
#include "commands/command_registry.h"
#include "world/world.h"

#include <functional>

namespace akashi::commands {

HelpCommands::HelpCommands(World &f_world, const CommandRegistry &f_commands) :
    m_world(f_world),
    m_commands(f_commands)
{}

// The caller's permissions, asked the way the dispatcher asks.
static std::function<bool(const QString &)> callerPermissions(CommandContext &f_context)
{
    return [&f_context](const QString &f_permission) {
        return f_context.canPerform(f_permission);
    };
}

// The areas where this caller may use a command, capped for
// readability, with the overflow counted instead of hidden.
QString HelpCommands::areasWhereUsable(CommandContext &f_context, const CommandRegistry *f_registry, const QString &f_name)
{
    QStringList l_open;
    int l_open_count = 0;
    const int l_area_count = m_world.areaCount();
    for (int i = 0; i < l_area_count; i++) {
        if (i == f_context.areaId())
            continue;
        if (f_registry->canUse(f_name, [&f_context, i](const QString &f_permission) { return f_context.canPerformIn(f_permission, i); })) {
            l_open_count++;
            if (l_open.size() < 3)
                l_open << m_world.areaName(i);
        }
    }
    if (l_open.isEmpty())
        return {};
    QString l_text = l_open.join(", ");
    if (l_open_count > l_open.size())
        l_text += ", +" + QString::number(l_open_count - l_open.size()) + " more";
    return l_text;
}

void HelpCommands::cmdCommands(CommandContext &f_context)
{
    QStringList l_entries;
    l_entries << "Allowed commands:";

    // Verbs closed here but open in another area's offers are annotated,
    // never hidden - a command blinking away reads as "removed".
    QStringList l_elsewhere;
    const CommandRegistry *l_registry = &m_commands;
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

void HelpCommands::cmdHelp(CommandContext &f_context)
{
    const CommandRegistry *l_registry = &m_commands;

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

void HelpCommands::registerIn(CommandRegistry &f_registry)
{
    f_registry.registerCommand(
        {.name = QStringLiteral("commands"), .permissions = {akashi::permission::info_commands}, .description = QStringLiteral("Lists all commands available to you.")},
        std::bind_front(&HelpCommands::cmdCommands, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("help"), .permissions = {akashi::permission::info_help}, .description = QStringLiteral("Displays help for a command."), .arguments = {Argument::text("command").from("command").suggesting({"all"}).meaning("the name of a command, or all").orNothing()}},
        std::bind_front(&HelpCommands::cmdHelp, this), QStringLiteral("core"));
}

} // namespace akashi::commands
