// AI-generated: written by Claude.
#pragma once

#include "akashi_core_export.h"

#include <QString>

namespace akashi {
class CommandContext;
class CommandRegistry;
class ConfigStore;
class Log;
class SettingPages;
}

namespace akashi::commands {

// Changes the settings of the server and its plugins while it runs.
class AKASHI_CORE_EXPORT ConfigCommands
{
  public:
    ConfigCommands(ConfigStore &f_config, const SettingPages &f_pages, Log &f_log);

    // It has to live as long as the commands are used.
    void registerIn(CommandRegistry &f_registry);

  private:
    void cmdPages(CommandContext &f_context);
    void cmdShowPage(CommandContext &f_context);
    void cmdShowSetting(CommandContext &f_context);
    void cmdChange(CommandContext &f_context);

    // Empty, after telling the caller, when there is no such page for them.
    QString fileFor(CommandContext &f_context) const;

    ConfigStore &m_config;
    const SettingPages &m_pages;
    Log &m_log;
};

} // namespace akashi::commands
