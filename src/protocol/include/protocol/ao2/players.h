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

} // namespace ao2
