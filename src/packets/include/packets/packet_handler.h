#pragma once

// Server internals: this can change with any server build. A plugin that
// includes it lists "internals" in its plugin.json and is rebuilt with every
// server.

#include "akashi_core_export.h"
#include "packets/packet_context.h"
#include "protocol/packet.h"

#include <QString>

namespace akashi {

// What the dispatcher checks before a handler runs.
// The permission is an ACL caption like "KICK"; empty means anyone.
struct PacketSpec
{
    QString header;
    QString required_permission;
};

// Handles one packet type. The packet's definition in the protocol library
// reads the values; a packet it cannot read is dropped.
class AKASHI_CORE_EXPORT PacketHandler
{
  public:
    virtual ~PacketHandler() = default;
    virtual void handle(const Packet &f_packet, PacketContext &f_context) const = 0;
};

} // namespace akashi
