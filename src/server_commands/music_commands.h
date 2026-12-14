#pragma once

namespace akashi {
class AreaActions;
class CommandContext;
class CommandRegistry;
class MusicActions;
}

namespace akashi::commands {

// Songs, the jukebox and the list of music.
class MusicCommands
{
  public:
    MusicCommands(AreaActions &f_area_actions, MusicActions &f_music_actions);

    // It has to live as long as the commands are used.
    void registerIn(CommandRegistry &f_registry);

  private:
    void cmdPlay(CommandContext &f_context);
    void cmdPlayAmbience(CommandContext &f_context);
    void cmdToggleMusic(CommandContext &f_context);
    void cmdToggleJukebox(CommandContext &f_context);

    AreaActions &m_area_actions;
    MusicActions &m_music_actions;
};

} // namespace akashi::commands
