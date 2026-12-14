#pragma once

#include "core/actions/ooc_chat_actions.h"

namespace akashi {
class CommandContext;
class CommandRegistry;
class OocChatActions;
class World;
}

namespace akashi::commands {

// Everything that people say with a command, and what they want to hear.
class ChatCommands
{
  public:
    ChatCommands(OocChatActions &f_ooc_chat_actions, World &f_world);

    // It has to live as long as the commands are used.
    void registerIn(CommandRegistry &f_registry);

  private:
    void cmdG(CommandContext &f_context);
    void cmdNeed(CommandContext &f_context);
    void cmdPM(CommandContext &f_context);
    void cmdM(CommandContext &f_context);
    void cmdGM(CommandContext &f_context);
    void cmdLM(CommandContext &f_context);
    void cmdA(CommandContext &f_context);
    void cmdS(CommandContext &f_context);

    void say(CommandContext &f_context, const OocMessage &f_message, int f_area_id);
    void say(CommandContext &f_context, ooc::Channel f_channel);

    OocChatActions &m_ooc_chat_actions;
    World &m_world;
};

} // namespace akashi::commands
