#pragma once

#include <QString>

class ServerSettings;

namespace akashi {
class CommandContext;
class CommandRegistry;
class CoreModerationService;
class PlayerDirectory;
class SanctionStore;
class TargetPlayer;
struct TextData;
}

namespace akashi::commands {

// Punishments that stay until they are lifted, like a mute.
class SanctionCommands
{
  public:
    SanctionCommands(const PlayerDirectory &f_players, const SanctionStore &f_sanctions, const ServerSettings &f_settings, CoreModerationService &f_moderation, const TextData &f_texts);

    // It has to live as long as the commands are used.
    void registerIn(CommandRegistry &f_registry);

  private:
    void cmdGimp(CommandContext &f_context);
    void cmdUngimp(CommandContext &f_context);
    void cmdDisemvowel(CommandContext &f_context);
    void cmdUnDisemvowel(CommandContext &f_context);
    void cmdShake(CommandContext &f_context);
    void cmdUnShake(CommandContext &f_context);
    void cmdMedieval(CommandContext &f_context);
    void cmdUnmedieval(CommandContext &f_context);
    void cmdLiftSanction(CommandContext &f_context);
    void cmdMute(CommandContext &f_context);
    void cmdUnmute(CommandContext &f_context);
    void cmdOocMute(CommandContext &f_context);
    void cmdOocUnmute(CommandContext &f_context);
    void cmdBlockWtce(CommandContext &f_context);
    void cmdUnblockWtce(CommandContext &f_context);
    void cmdBlockDj(CommandContext &f_context);
    void cmdUnblockDj(CommandContext &f_context);

    bool applySanction(CommandContext &f_context, TargetPlayer &f_target, const QString &f_sanction_id, const QString &f_data = {});
    void liftSanction(CommandContext &f_context, TargetPlayer &f_target, const QString &f_sanction_id);
    bool sanctionWithoutPlayer(CommandContext &f_context, const QString &f_sanction_id, bool f_lifts);
    void sanctionTarget(CommandContext &f_context, const QString &f_sanction_id, const QString &f_already, const QString &f_done, const QString &f_told);
    void unsanctionTarget(CommandContext &f_context, const QString &f_sanction_id, const QString &f_not_sanctioned, const QString &f_done, const QString &f_told);

    const PlayerDirectory &m_players;
    const SanctionStore &m_sanctions;
    const ServerSettings &m_settings;
    CoreModerationService &m_moderation;
    const TextData &m_texts;
};

} // namespace akashi::commands
