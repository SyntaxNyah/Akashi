#pragma once

#include <QString>

class ServerSettings;

namespace akashi {
class Broadcaster;
class CommandContext;
class CommandRegistry;
class NotecardActions;
class TimerActions;
class World;
struct TextData;
}

namespace akashi::commands {

// Dice, timers, note cards and other things for a roleplay.
class RoleplayCommands
{
  public:
    RoleplayCommands(NotecardActions &f_notecard_actions, TimerActions &f_timer_actions, World &f_world, const ServerSettings &f_settings, const Broadcaster &f_broadcaster, const TextData &f_texts);

    // It has to live as long as the commands are used.
    void registerIn(CommandRegistry &f_registry);

  private:
    void cmdRoll(CommandContext &f_context);
    void cmdRollA(CommandContext &f_context);
    void cmdRollP(CommandContext &f_context);
    void cmdTimer(CommandContext &f_context);
    void cmdNotecard(CommandContext &f_context);
    void cmdNotecardClear(CommandContext &f_context);
    void cmdNotecardReveal(CommandContext &f_context);
    void cmd8Ball(CommandContext &f_context);
    void cmdSubtheme(CommandContext &f_context);

    void diceThrower(CommandContext &f_context, int f_sides, int f_dice, bool f_private, int f_modifier = 0);
    QString describeTimer(CommandContext &f_context, int f_number);
    void roll(CommandContext &f_context, bool f_private);
    void writeNotecard(CommandContext &f_context, const QString &f_text);

    NotecardActions &m_notecard_actions;
    TimerActions &m_timer_actions;
    World &m_world;
    const ServerSettings &m_settings;
    const Broadcaster &m_broadcaster;
    const TextData &m_texts;
};

} // namespace akashi::commands
