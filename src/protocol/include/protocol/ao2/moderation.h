#pragma once

// The packets of logging in and keeping order.
// Each can be read and written, so a server and a client share them. A packet
// that is too short reads as nothing.

#include "protocol/export.h"
#include "protocol/packet.h"

#include <QString>
#include <QStringList>

#include <optional>

namespace ao2 {

// ZZ: a player calls for a moderator.
struct PROTOCOL_EXPORT ModcallToServer
{
    QString reason;
    int player_id = -1; // who it is about, or -1

    static std::optional<ModcallToServer> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// ZZ: moderators learn about a call.
struct PROTOCOL_EXPORT ModcallToClient
{
    QString message;

    static std::optional<ModcallToClient> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// MA: a moderator kicks or bans someone from the client's window.
struct PROTOCOL_EXPORT ModActionToServer
{
    int player_id = -1;
    int minutes = 0; // 0 kicks, -1 bans for good
    QString reason;

    static std::optional<ModActionToServer> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// AUTH: a client logs in. It names the login system it speaks to.
struct PROTOCOL_EXPORT LoginToServer
{
    QString system;
    QStringList values;

    static std::optional<LoginToServer> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// AUTH: how a login went: 1 worked, 0 failed, -1 logged out, or "challenge" with
// what the login system asks next.
struct PROTOCOL_EXPORT LoginToClient
{
    QString result;
    QStringList values;

    static std::optional<LoginToClient> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// BD: the connection is refused or ended, with the reason.
struct PROTOCOL_EXPORT DisconnectToClient
{
    QString reason;

    static std::optional<DisconnectToClient> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// KK: the player was kicked.
struct PROTOCOL_EXPORT KickToClient
{
    QString reason;

    static std::optional<KickToClient> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// KB: the player was banned.
struct PROTOCOL_EXPORT BanToClient
{
    QString reason;

    static std::optional<BanToClient> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

} // namespace ao2
