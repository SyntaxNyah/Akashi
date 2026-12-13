#pragma once

namespace akashi {
class CommandService;
class CommandContext;
}

namespace akashi::commands {

// The command handlers this file exports to the registry.
void cmdPlugin(akashi::CommandContext &f_context);

void registerPluginCommands(akashi::CommandService &f_registry);

} // namespace akashi::commands
