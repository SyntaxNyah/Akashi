#pragma once

// The packets about characters and the player list.
// Each can be read and written, so a server and a client share them. A packet
// that is too short reads as nothing.

#include "protocol/ao2/names.h"
#include "protocol/export.h"
#include "protocol/packet.h"

#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

namespace ao2 {

// CC: the client picks a character; -1 means none. The player number and the
// hardware id are sent along, but the server knows both.
struct PROTOCOL_EXPORT CharacterToServer
{
    int player_id = -1;
    int character = -1;
    QString hardware_id;

    static std::optional<CharacterToServer> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// PV: the character the client plays from now on.
struct PROTOCOL_EXPORT CharacterToClient
{
    int player_id = -1;
    int character = -1;

    static std::optional<CharacterToClient> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// PW: the password for a protected character.
struct PROTOCOL_EXPORT CharacterPasswordToServer
{
    QString password;

    static std::optional<CharacterPasswordToServer> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// CharsCheck: which characters of the list are in use.
struct PROTOCOL_EXPORT CharactersTakenToClient
{
    QList<bool> taken;

    static std::optional<CharactersTakenToClient> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// PR: adds an entry to the player list or removes one.
struct PROTOCOL_EXPORT PlayerListToClient
{
    int player_id = -1;
    int update = PLAYER_LIST_ADD; // one of PlayerListUpdate

    static std::optional<PlayerListToClient> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// PU: one changed value of a player list entry.
struct PROTOCOL_EXPORT PlayerDataToClient
{
    int player_id = -1;
    int type = PLAYER_DATA_NAME; // one of PlayerDataType
    QString value;

    static std::optional<PlayerDataToClient> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// AP: the client wants one more player over this connection.
struct PROTOCOL_EXPORT AddPlayerToServer
{
    static std::optional<AddPlayerToServer> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// AP: the number of the new player, or why there is none. From here on both
// sides mark packets that are about one player with its number. A packet
// without one is for all players of the connection, and from the client it is
// about the first.
struct PROTOCOL_EXPORT AddPlayerToClient
{
    int player_id = -1;
    QString refusal;

    static std::optional<AddPlayerToClient> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// RP: the player that this packet is about leaves. The first one only leaves
// with the connection.
struct PROTOCOL_EXPORT RemovePlayerToServer
{
    static std::optional<RemovePlayerToServer> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

} // namespace ao2
