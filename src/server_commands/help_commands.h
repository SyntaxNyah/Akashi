#pragma once

#include <QString>

namespace akashi {
class CommandContext;
class CommandRegistry;
class World;
}

namespace akashi::commands {

// Which commands there are and how to use them.
class HelpCommands
{
  public:
    HelpCommands(World &f_world, const CommandRegistry &f_commands);

    // It has to live as long as the commands are used.
    void registerIn(CommandRegistry &f_registry);

  private:
    void cmdCommands(CommandContext &f_context);
    void cmdHelp(CommandContext &f_context);

    QString areasWhereUsable(CommandContext &f_context, const CommandRegistry *f_registry, const QString &f_name);

    World &m_world;
    const CommandRegistry &m_commands;
};

} // namespace akashi::commands
