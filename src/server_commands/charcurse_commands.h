#pragma once

class ServerSettings;

namespace akashi {
class Broadcaster;
class CharacterActions;
class CharacterList;
class ClientIdentity;
class CommandContext;
class CommandRegistry;
class CoreModerationService;
struct CharacterChange;
struct Outcome;
}

namespace akashi::commands {

// Limits somebody to a few characters.
class CharcurseCommands
{
  public:
    CharcurseCommands(CharacterActions &f_character_actions, const ServerSettings &f_settings, const Broadcaster &f_broadcaster, const CharacterList &f_characters, CoreModerationService &f_moderation);

    // It has to live as long as the commands are used.
    void registerIn(CommandRegistry &f_registry);

  private:
    void cmdCharCurse(CommandContext &f_context);
    void cmdUnCharCurse(CommandContext &f_context);

    Outcome changeCharacter(CommandContext &f_context, const ClientIdentity &f_identity, const CharacterChange &f_change);

    CharacterActions &m_character_actions;
    const ServerSettings &m_settings;
    const Broadcaster &m_broadcaster;
    const CharacterList &m_characters;
    CoreModerationService &m_moderation;
};

} // namespace akashi::commands
