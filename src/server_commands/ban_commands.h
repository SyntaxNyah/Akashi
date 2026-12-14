#pragma once

class ServerSettings;

namespace akashi {
class BanStore;
class CommandContext;
class CommandRegistry;
class CoreModerationService;
class PlayerDirectory;
}

namespace akashi::commands {

// Bans and kicks, also of somebody who left.
class BanCommands
{
  public:
    BanCommands(const PlayerDirectory &f_players, const BanStore &f_bans, const ServerSettings &f_settings, CoreModerationService &f_moderation);

    // It has to live as long as the commands are used.
    void registerIn(CommandRegistry &f_registry);

  private:
    void cmdBan(CommandContext &f_context);
    void cmdKick(CommandContext &f_context);
    void cmdBans(CommandContext &f_context);
    void cmdLeft(CommandContext &f_context);
    void cmdUnban(CommandContext &f_context);
    void cmdBanInfo(CommandContext &f_context);
    void cmdKickUid(CommandContext &f_context);
    void cmdUpdateBan(CommandContext &f_context);
    void cmdKickOther(CommandContext &f_context);

    const PlayerDirectory &m_players;
    const BanStore &m_bans;
    const ServerSettings &m_settings;
    CoreModerationService &m_moderation;
};

} // namespace akashi::commands
