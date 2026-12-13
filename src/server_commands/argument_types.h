#pragma once

namespace akashi {
class CommandRegistry;
}

namespace akashi::commands {

// The types of arguments only this server has, for Argument::of():
// "player" is the ID of somebody who is here, and "until" a point in time.
void registerArgumentTypes(CommandRegistry &f_registry);

} // namespace akashi::commands
