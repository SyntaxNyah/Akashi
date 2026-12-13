#pragma once

// Server internals: this can change with any server build. A plugin that
// includes it lists "internals" in its plugin.json and is rebuilt with every
// server.

#include "akashi_core_export.h"

#include <QStringList>

namespace akashi {

class PacketRegistry;

// Registers the handlers for the handshake packet family:
// HI, ID, askchaa, RC, RM, RD and CC.
AKASHI_CORE_EXPORT void registerHandshakePackets(PacketRegistry &f_handlers);

// Every capability this server speaks; callers append the one auth token
// naming their active system.
AKASHI_CORE_EXPORT QStringList serverFeatures();

} // namespace akashi
