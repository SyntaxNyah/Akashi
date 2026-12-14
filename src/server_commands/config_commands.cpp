// AI-generated: written by Claude.
#include "server_commands/config_commands.h"

#include "akashi/command_context.h"
#include "akashi/command_spec.h"
#include "akashi/log_event.h"
#include "akashi/permissions.h"
#include "commands/command_registry.h"
#include "core/client_identity.h"
#include "core/setting_pages.h"
#include "log/log.h"
#include "settings/config_store.h"

#include <algorithm>
#include <functional>

namespace akashi::commands {

ConfigCommands::ConfigCommands(ConfigStore &f_config, const SettingPages &f_pages, Log &f_log) :
    m_config(f_config),
    m_pages(f_pages),
    m_log(f_log)
{}

QString ConfigCommands::fileFor(CommandContext &f_context) const
{
    const QString l_page = f_context.text("page");
    const QString l_file = m_pages.mayOpen(f_context.identity(), l_page) ? m_pages.fileOf(l_page) : QString();
    if (l_file.isEmpty()) {
        f_context.reply("There are no settings called " + l_page + " for you. /config lists what there is.");
    }
    return l_file;
}

void ConfigCommands::cmdPages(CommandContext &f_context)
{
    QStringList l_lines{"=== Settings ==="};
    const QList<QJsonObject> l_pages = m_pages.pagesFor(f_context.identity());
    for (const QJsonObject &l_page : l_pages) {
        const QString l_name = l_page.value(QStringLiteral("page")).toString();
        // The settings of an area have commands of their own.
        if (!m_pages.fileOf(l_name).isEmpty()) {
            l_lines.append(l_name);
        }
    }
    f_context.reply(l_lines.join('\n'));
}

static QString describe(const QJsonObject &f_setting)
{
    QString l_value = f_setting.value(QStringLiteral("value")).toString();
    if (f_setting.value(QStringLiteral("secret")).toBool()) {
        l_value = f_setting.value(QStringLiteral("is_set")).toBool() ? "(set, not shown)" : "(not set)";
    }
    return f_setting.value(QStringLiteral("name")).toString() + " = " + l_value;
}

void ConfigCommands::cmdShowPage(CommandContext &f_context)
{
    if (fileFor(f_context).isEmpty()) {
        return;
    }
    QStringList l_lines{"=== " + f_context.text("page") + " ==="};
    const QList<QJsonObject> l_settings = m_pages.settingsFor(f_context.identity(), f_context.text("page"));
    for (const QJsonObject &l_setting : l_settings) {
        l_lines.append(describe(l_setting));
    }
    f_context.reply(l_lines.join('\n'));
}

void ConfigCommands::cmdShowSetting(CommandContext &f_context)
{
    if (fileFor(f_context).isEmpty()) {
        return;
    }
    const QList<QJsonObject> l_settings = m_pages.settingsFor(f_context.identity(), f_context.text("page"));
    for (const QJsonObject &l_setting : l_settings) {
        if (l_setting.value(QStringLiteral("name")) == f_context.text("setting")) {
            f_context.reply(describe(l_setting) + '\n' + l_setting.value(QStringLiteral("description")).toString());
            return;
        }
    }
    f_context.reply("There is no setting called " + f_context.text("setting") + " for you.");
}

void ConfigCommands::cmdChange(CommandContext &f_context)
{
    const QString l_file = fileFor(f_context);
    if (l_file.isEmpty()) {
        return;
    }
    const QString l_key = f_context.text("setting");
    const QList<ConfigEntry> l_entries = m_config.entries(l_file);
    const auto l_entry = std::find_if(l_entries.cbegin(), l_entries.cend(), [&l_key](const ConfigEntry &f_entry) { return f_entry.key() == l_key; });
    if (l_entry == l_entries.cend() || !SettingPages::maySee(f_context.identity(), *l_entry)) {
        f_context.reply("There is no setting called " + l_key + " for you.");
        return;
    }
    if (const auto l_refusal = SettingPages::refusalFor(f_context.identity(), *l_entry)) {
        f_context.reply(*l_refusal);
        return;
    }

    // Empty arguments of a command are dropped, so this stands for nothing.
    const QString l_value = f_context.text("value") == QStringLiteral("\"\"") ? QString() : f_context.text("value");
    const QString l_old = m_config.value(l_file, l_key).toString();
    const auto l_problem = m_config.change(l_file, l_key, l_value);
    const QString l_new = m_config.value(l_file, l_key).toString();
    if (l_new != l_old) {
        const bool l_is_secret = l_entry->options().is_secret;
        m_log.add(LogEvent{.type = log_type::CMD,
                           .area = f_context.areaName(),
                           .char_name = f_context.character(),
                           .ooc_name = f_context.name(),
                           .ipid = f_context.ipid(),
                           .message = QStringLiteral("config"),
                           .args = f_context.text("page") + ' ' + l_key + (l_is_secret ? QStringLiteral(" was changed") : " was changed from \"" + l_old + "\" to \"" + l_new + '"'),
                           .moderator = f_context.moderatorName()});
    }
    if (l_problem) {
        f_context.reply(*l_problem);
        return;
    }
    f_context.reply(l_key + (l_entry->options().needs_restart ? " is changed. It counts after a restart." : " is changed."));
}

void ConfigCommands::registerIn(CommandRegistry &f_registry)
{
    // Each setting has a permission of its own on top, see SettingOptions.
    const RequiredPermissions l_permissions{permission::settings_server, permission::settings_plugins, permission::motd};
    const Argument l_page = Argument::text("page").from("setting_page").meaning("server, or plugin/ and the ID of a plugin");
    const Argument l_setting = Argument::text("setting").from("setting").meaning("the name of a setting");
    CommandSpec l_config;
    l_config.name = QStringLiteral("config");
    l_config.description = QStringLiteral("Shows and changes the settings of the server and its plugins.");
    l_config.variants = {
        {.id = QStringLiteral("pages"), .max_args = 0, .permissions = l_permissions, .usage = QStringLiteral("/config"), .description = QStringLiteral("Lists whose settings you can change."), .handler = std::bind_front(&ConfigCommands::cmdPages, this)},
        {.id = QStringLiteral("page"), .permissions = l_permissions, .description = QStringLiteral("Lists the settings with their values."), .handler = std::bind_front(&ConfigCommands::cmdShowPage, this), .arguments = {l_page}},
        {.id = QStringLiteral("show"), .permissions = l_permissions, .description = QStringLiteral("Explains one setting."), .handler = std::bind_front(&ConfigCommands::cmdShowSetting, this), .arguments = {l_page, l_setting}},
        // The log of commands shows what was typed, so this writes its own entry.
        {.id = QStringLiteral("change"), .permissions = l_permissions, .description = QStringLiteral("Changes a setting. Two quotes, \"\", make it empty."), .handler = std::bind_front(&ConfigCommands::cmdChange, this), .arguments = {l_page, l_setting, Argument::rest("value").from("setting_value").meaning("the new value").secret()}},
    };
    f_registry.registerCommand(l_config, QStringLiteral("core"));
}

} // namespace akashi::commands
