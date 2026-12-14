#pragma once

// Server internals: this can change with any server build. A plugin that
// includes it lists "internals" in its plugin.json and is rebuilt with every
// server.

#include "protocol/packet.h"

#include <QString>

#include <functional>

namespace akashi {

class ClientIdentity;

// What the dispatcher checks before a handler runs.
// The permission is an ACL caption like "KICK"; empty means anyone.
struct PacketSpec
{
    QString header;
    QString required_permission;
};

// Does what a packet asks for. f_identity is the player that the packet is
// about. What the packet says is read with its definition in the protocol
// library, and one that cannot be read is dropped.
using PacketHandler = std::function<void(const Packet &f_packet, ClientIdentity &f_identity)>;

} // namespace akashi
