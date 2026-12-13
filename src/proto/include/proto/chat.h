#pragma once

// Server internals: this can change with any server build. A plugin that
// includes it lists "internals" in its plugin.json and is rebuilt with every
// server.

#include "akashi_core_export.h"

namespace akashi {

class PacketRegistry;
class PacketCodecRegistry;

// Registers the handlers and codecs for the chat packet family:
// CT, DE, EE and SETCASE. MS follows once its message type exists.
AKASHI_CORE_EXPORT void registerChatPackets(PacketRegistry &f_handlers, PacketCodecRegistry &f_codecs);

} // namespace akashi
