#pragma once

namespace akashi {
class CommandContext;
class CommandRegistry;
class World;
class WorldEditor;
}

namespace akashi::commands {

// Adds, changes, saves and loads areas and floors.
class WorldCommands
{
  public:
    WorldCommands(World &f_world, WorldEditor &f_world_editor);

    // It has to live as long as the commands are used.
    void registerIn(CommandRegistry &f_registry);

  private:
    void cmdCreateArea(CommandContext &f_context);
    void cmdCreateFloor(CommandContext &f_context);
    void cmdRenameArea(CommandContext &f_context);
    void cmdRenameFloor(CommandContext &f_context);
    void cmdRemoveArea(CommandContext &f_context);
    void cmdRemoveFloor(CommandContext &f_context);
    void cmdSaveWorld(CommandContext &f_context);
    void cmdLoadWorld(CommandContext &f_context);
    void cmdSaveFloor(CommandContext &f_context);
    void cmdLoadFloor(CommandContext &f_context);

    World &m_world;
    WorldEditor &m_world_editor;
};

} // namespace akashi::commands
