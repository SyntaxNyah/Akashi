#pragma once

// Server internals: this can change with any server build. A plugin that
// includes it lists "internals" in its plugin.json and is rebuilt with every
// server.

#include "akashi_core_export.h"

namespace akashi {

class PacketRegistry;

// Registers the MS handler.
AKASHI_CORE_EXPORT void registerIcPackets(PacketRegistry &f_handlers);

} // namespace akashi
