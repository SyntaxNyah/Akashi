#pragma once

namespace akashi {
class CharacterActions;
class CharacterList;
class ClientIdentity;
class CommandContext;
class CommandRegistry;
class PlayerDirectory;
struct CharacterChange;
struct Outcome;
}

namespace akashi::commands {

// What somebody plays, where they stand and how they look.
class CharacterCommands
{
  public:
    CharacterCommands(CharacterActions &f_character_actions, const PlayerDirectory &f_players, const CharacterList &f_characters);

    // It has to live as long as the commands are used.
    void registerIn(CommandRegistry &f_registry);

  private:
    void cmdPos(CommandContext &f_context);
    void cmdForcePos(CommandContext &f_context);
    void cmdSwitch(CommandContext &f_context);
    void cmdRandomChar(CommandContext &f_context);
    void cmdCharSelect(CommandContext &f_context);

    Outcome changeCharacter(CommandContext &f_context, const ClientIdentity &f_identity, const CharacterChange &f_change);

    CharacterActions &m_character_actions;
    const PlayerDirectory &m_players;
    const CharacterList &m_characters;
};

} // namespace akashi::commands
