#pragma once

// The packets of connecting and joining.
// Each can be read and written, so a server and a client share them. A packet
// that is too short reads as nothing.

#include "protocol/export.h"
#include "protocol/packet.h"

#include <QString>
#include <QStringList>

#include <optional>

namespace ao2 {

// decryptor: the first packet a client gets. It only says that nothing is encrypted.
struct PROTOCOL_EXPORT DecryptorToClient
{
    QString key = "NOENCRYPT";

    static std::optional<DecryptorToClient> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// HI: the client names the machine it runs on.
struct PROTOCOL_EXPORT HardwareToServer
{
    QString hardware_id;

    static std::optional<HardwareToServer> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// ID: the client names its program and version.
struct PROTOCOL_EXPORT SoftwareToServer
{
    QString name;
    QString version;

    static std::optional<SoftwareToServer> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// ID: the server names its program and version, and the player number it gave out.
struct PROTOCOL_EXPORT SoftwareToClient
{
    int player_id = -1;
    QString name;
    QString version;

    static std::optional<SoftwareToClient> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// PN: how full the server is.
struct PROTOCOL_EXPORT PlayerCountToClient
{
    int players = 0;
    int max_players = 0;
    std::optional<QString> description = std::nullopt;

    static std::optional<PlayerCountToClient> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// FL: what this server can do, as a list of names.
struct PROTOCOL_EXPORT FeaturesToClient
{
    QStringList names;

    static std::optional<FeaturesToClient> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// ASS: where the client finds sprites, sounds and music.
struct PROTOCOL_EXPORT AssetUrlToClient
{
    QString url;

    static std::optional<AssetUrlToClient> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// askchaa: the client asks how much there is to load.
struct PROTOCOL_EXPORT ResourceCountToServer
{
    static std::optional<ResourceCountToServer> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// SI: how much there is to load. Evidence is always 0, it comes after joining.
struct PROTOCOL_EXPORT ResourceCountToClient
{
    int characters = 0;
    int evidence = 0;
    int music = 0;

    static std::optional<ResourceCountToClient> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// RC: the client asks for the characters.
struct PROTOCOL_EXPORT CharacterListToServer
{
    static std::optional<CharacterListToServer> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// SC: every character, in the order their numbers follow.
struct PROTOCOL_EXPORT CharacterListToClient
{
    QStringList names;

    static std::optional<CharacterListToClient> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// RM: the client asks for the areas and songs.
struct PROTOCOL_EXPORT MusicListToServer
{
    static std::optional<MusicListToServer> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// SM: the areas followed by the songs, in one list.
struct PROTOCOL_EXPORT MusicListToClient
{
    QStringList entries;

    static std::optional<MusicListToClient> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// RD: the client has loaded everything and wants to join.
struct PROTOCOL_EXPORT JoinToServer
{
    static std::optional<JoinToServer> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// DONE: the client may show the server.
struct PROTOCOL_EXPORT JoinToClient
{
    static std::optional<JoinToClient> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// CH: the regular sign of life of a client.
struct PROTOCOL_EXPORT KeepaliveToServer
{
    int character = -1;

    static std::optional<KeepaliveToServer> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// CHECK: the answer, from which the client measures its ping.
struct PROTOCOL_EXPORT KeepaliveToClient
{
    static std::optional<KeepaliveToClient> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

} // namespace ao2
