#pragma once

#include <QString>

#include <optional>

class ServerSettings;

namespace akashi {
class ClientIdentity;
struct Outcome;
}

namespace akashi::packets {

// Tells them why something was not done, or what it answered.
void replyWith(ClientIdentity &f_identity, const Outcome &f_outcome);

// Ends the connection with a message for the player.
void turnAway(ClientIdentity &f_identity, const QString &f_reason);

// Why somebody with this program may not join, or nothing when they may.
// f_software is empty when the client did not say.
std::optional<QString> refusalFor(const ServerSettings &f_settings, const QString &f_software, const QString &f_version);

} // namespace akashi::packets
