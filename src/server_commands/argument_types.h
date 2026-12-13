#pragma once

namespace akashi {
class CommandRegistry;
}

namespace akashi::commands {

// The types of arguments only this server has, for Argument::of():
// "person" is anybody a moderator can name, see CommandContext::findPerson(),
// and "until" a point in time.
void registerArgumentTypes(CommandRegistry &f_registry);

} // namespace akashi::commands
