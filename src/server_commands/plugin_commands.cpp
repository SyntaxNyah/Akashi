#include "server_commands/plugin_commands.h"

#include "akashi/command_context.h"
#include "akashi/permissions.h"
#include "commands/command_registry.h"
#include "plugins/plugin_manager.h"
#include "plugins/service_registry.h"

namespace akashi::commands {

static QString stateLabel(PluginInfo::State f_state)
{
    switch (f_state) {
    case PluginInfo::State::Stopped:
        return QStringLiteral("Stopped");
    case PluginInfo::State::Started:
        return QStringLiteral("Started");
    case PluginInfo::State::Failed:
        return QStringLiteral("Failed");
    }
    return QStringLiteral("Unknown");
}

static PluginManager *resolveManager(CommandContext &f_ctx)
{
    auto l_mgr = f_ctx.services()->resolve<PluginManager>(QStringLiteral("akashi.plugins"));
    if (!l_mgr) {
        f_ctx.reply(QStringLiteral("Plugin system is not available."));
        return nullptr;
    }
    return l_mgr.get();
}

static void listSubcommand(CommandContext &f_ctx)
{
    PluginManager *l_mgr = resolveManager(f_ctx);
    if (!l_mgr)
        return;

    const auto l_plugins = l_mgr->plugins();
    if (l_plugins.isEmpty()) {
        f_ctx.reply(QStringLiteral("No plugins found."));
        return;
    }

    QStringList l_lines;
    for (const PluginInfo &l_info : l_plugins) {
        QString l_line = l_info.id + QStringLiteral(" v") + l_info.version.toString() + QStringLiteral(" [") + stateLabel(l_info.state) + QStringLiteral("]");
        if (l_info.state == PluginInfo::State::Started)
            l_line += QStringLiteral(" booted ") + QString::number(l_info.boot_ms) + QStringLiteral(" ms");
        if (!l_info.error.isEmpty())
            l_line += QStringLiteral(" because ") + l_info.error;
        if (!l_info.uses.isEmpty())
            l_line += QStringLiteral(" uses: ") + l_info.uses.join(QStringLiteral(", "));
        if (!l_info.needs.isEmpty())
            l_line += QStringLiteral(" needs: ") + l_info.needs.join(QStringLiteral(", "));
        l_lines.append(l_line);
    }
    f_ctx.reply(l_lines.join(QStringLiteral("\n")));
}

static void loadSubcommand(CommandContext &f_ctx)
{
    PluginManager *l_mgr = resolveManager(f_ctx);
    if (!l_mgr)
        return;

    const QString l_id = f_ctx.argument(1);
    if (l_mgr->loadPlugin(l_id)) {
        const auto l_info = l_mgr->pluginInfo(l_id);
        f_ctx.reply(QStringLiteral("Plugin loaded: ") + l_id + (l_info ? QStringLiteral(" v") + l_info->version.toString() : QString()));
    }
    else {
        f_ctx.reply(QStringLiteral("Plugin %1 was not loaded: %2.").arg(l_id, l_mgr->lastError()));
    }
}

static void unloadSubcommand(CommandContext &f_ctx)
{
    PluginManager *l_mgr = resolveManager(f_ctx);
    if (!l_mgr)
        return;

    const QString l_id = f_ctx.argument(1);
    bool l_cascade = f_ctx.argc() > 2 && f_ctx.argument(2) == QStringLiteral("--cascade");

    if (l_mgr->unloadPlugin(l_id, l_cascade))
        f_ctx.reply(QStringLiteral("Plugin unloaded: ") + l_id);
    else
        f_ctx.reply(QStringLiteral("Plugin %1 was not unloaded: %2. --cascade also unloads what needs it.").arg(l_id, l_mgr->lastError()));
}

static void reloadSubcommand(CommandContext &f_ctx)
{
    PluginManager *l_mgr = resolveManager(f_ctx);
    if (!l_mgr)
        return;

    const QString l_id = f_ctx.argument(1);
    if (l_mgr->reloadPlugin(l_id)) {
        const auto l_info = l_mgr->pluginInfo(l_id);
        f_ctx.reply(QStringLiteral("Plugin reloaded: ") + l_id + (l_info ? QStringLiteral(" v") + l_info->version.toString() : QString()));
    }
    else {
        const auto l_info = l_mgr->pluginInfo(l_id);
        const bool l_kept = l_info && l_info->state == PluginInfo::State::Started;
        f_ctx.reply(QStringLiteral("Plugin %1 was not reloaded: %2. %3")
                        .arg(l_id, l_mgr->lastError(),
                             l_kept ? QStringLiteral("v%1 is still running.").arg(l_info->version.toString()) : QStringLiteral("It is not running.")));
    }
}

void cmdPlugin(CommandContext &f_context)
{
    if (f_context.argc() < 1) {
        f_context.reply(QStringLiteral("Usage: /plugin <list|load|unload|reload> [id] [--cascade]"));
        return;
    }

    const QString l_sub = f_context.argument(0);
    if (l_sub == QStringLiteral("list"))
        listSubcommand(f_context);
    else if (l_sub == QStringLiteral("load"))
        loadSubcommand(f_context);
    else if (l_sub == QStringLiteral("unload"))
        unloadSubcommand(f_context);
    else if (l_sub == QStringLiteral("reload"))
        reloadSubcommand(f_context);
    else
        f_context.reply(QStringLiteral("Unknown subcommand: ") + l_sub + QStringLiteral(". Use list, load, unload, or reload."));
}

void registerPluginCommands(CommandRegistry &f_registry)
{
    CommandSpec l_spec;
    l_spec.name = QStringLiteral("plugin");
    l_spec.permissions = {permission::super};
    l_spec.arguments = {Argument::choice("what", {"list", "load", "unload", "reload"}), Argument::text("id").from("plugin").orNothing(), Argument::choice("option", {"--cascade"}).meaning("also unloads what needs the plugin").orNothing()};
    l_spec.description = QStringLiteral("Manage server plugins.");

    f_registry.registerCommand(l_spec, cmdPlugin, QStringLiteral("core"));
}

} // namespace akashi::commands
