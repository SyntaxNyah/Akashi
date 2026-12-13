#pragma once

// Server internals: this can change with any server build. A plugin that
// includes it lists "internals" in its plugin.json and is rebuilt with every
// server.

#include "akashi_core_export.h"

namespace akashi {

class PacketRegistry;
class PacketCodecRegistry;

// Registers the handlers and codecs for the moderation packet family:
// ZZ modcalls and MA kick/ban actions from the mod call dialog.
AKASHI_CORE_EXPORT void registerModerationPackets(PacketRegistry &f_handlers, PacketCodecRegistry &f_codecs);

} // namespace akashi
