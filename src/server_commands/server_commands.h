#pragma once

#include <QString>

class ServerSettings;

namespace akashi {
class Broadcaster;
class CommandContext;
class CommandRegistry;
class ConfigStore;
class PlayerDirectory;
}

namespace akashi::commands {

// The server as a whole: who made it, who runs it and its notices.
class ServerCommands
{
  public:
    ServerCommands(const PlayerDirectory &f_players, ServerSettings &f_settings, const Broadcaster &f_broadcaster, ConfigStore &f_config);

    // It has to live as long as the commands are used.
    void registerIn(CommandRegistry &f_registry);

  private:
    void cmdMods(CommandContext &f_context);
    void cmdMotd(CommandContext &f_context);
    void cmdSetMotd(CommandContext &f_context);
    void cmdReload(CommandContext &f_context);
    void cmdNotice(CommandContext &f_context);
    void cmdNoticeG(CommandContext &f_context);

    void sendNotice(CommandContext &f_context, const QString &f_notice, bool f_global = false);

    const PlayerDirectory &m_players;
    ServerSettings &m_settings;
    const Broadcaster &m_broadcaster;
    ConfigStore &m_config;
};

} // namespace akashi::commands
