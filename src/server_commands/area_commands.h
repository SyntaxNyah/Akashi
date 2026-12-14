#pragma once

#include "akashi_core_export.h"

#include <QString>

namespace akashi {
class AreaActions;
class BackgroundActions;
class CommandContext;
class CommandRegistry;
class MovementActions;
class PlayerDirectory;
class World;
}

namespace akashi::commands {

// Who is in an area, how it is set up and who runs it.
class AKASHI_CORE_EXPORT AreaCommands
{
  public:
    AreaCommands(AreaActions &f_area_actions, BackgroundActions &f_background_actions, MovementActions &f_movement_actions, const PlayerDirectory &f_players, World &f_world);

    // It has to live as long as the commands are used.
    void registerIn(CommandRegistry &f_registry);

  private:
    void cmdGetArea(CommandContext &f_context);
    void cmdGetAreas(CommandContext &f_context);
    void cmdArea(CommandContext &f_context);
    void cmdCm(CommandContext &f_context);
    void cmdUncmOwn(CommandContext &f_context);
    void cmdUncmOther(CommandContext &f_context);
    void cmdInvite(CommandContext &f_context);
    void cmdUninvite(CommandContext &f_context);
    void cmdAreaLock(CommandContext &f_context);
    void cmdAreaSpectate(CommandContext &f_context);
    void cmdAreaUnlock(CommandContext &f_context);
    void cmdAreaKick(CommandContext &f_context);
    void cmdBackground(CommandContext &f_context);
    void cmdSide(CommandContext &f_context);
    void cmdLockBackground(CommandContext &f_context);
    void cmdUnlockBackground(CommandContext &f_context);
    void cmdStatus(CommandContext &f_context);
    void cmdIgnoreBgList(CommandContext &f_context);
    void cmdAreaMessage(CommandContext &f_context);
    void cmdToggleMessage(CommandContext &f_context);
    void cmdClearMessage(CommandContext &f_context);
    void cmdToggleWtce(CommandContext &f_context);
    void cmdToggleShouts(CommandContext &f_context);
    void cmdFloors(CommandContext &f_context);
    void cmdFloor(CommandContext &f_context);
    void cmdWebfiles(CommandContext &f_context);
    void cmdMedievalMode(CommandContext &f_context);
    void cmdAllowBlankposting(CommandContext &f_context);
    void cmdForceNointPres(CommandContext &f_context);
    void cmdAllowIniswap(CommandContext &f_context);

    QStringList buildAreaList(CommandContext &f_context, int f_area_index);
    void changeInvitation(CommandContext &f_context, int f_player, bool f_invited);
    void changeMessage(CommandContext &f_context, const QString &f_message);

    AreaActions &m_area_actions;
    BackgroundActions &m_background_actions;
    MovementActions &m_movement_actions;
    const PlayerDirectory &m_players;
    World &m_world;
};

} // namespace akashi::commands
