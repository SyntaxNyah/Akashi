#pragma once

// The packets about music.
// Each can be read and written, so a server and a client share them. A packet
// that is too short reads as nothing.

#include "protocol/export.h"
#include "protocol/packet.h"

#include <QString>
#include <QStringList>

#include <optional>

namespace ao2 {

// MC: the client picks an entry of its music list. That is a song, or the name
// of an area it wants to move to.
struct PROTOCOL_EXPORT MusicToServer
{
    QString entry;
    int character = -1;
    std::optional<QString> showname = std::nullopt;
    std::optional<int> effects = std::nullopt; // how the song fades in

    static std::optional<MusicToServer> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// MC: a song starts.
struct PROTOCOL_EXPORT MusicToClient
{
    QString song;
    int character = -1; // -1 when nobody picked it
    std::optional<QString> showname = std::nullopt;
    std::optional<bool> loops = std::nullopt;
    std::optional<int> channel = std::nullopt; // 0 music, 1 ambience
    std::optional<int> effects = std::nullopt; // how the song fades in

    static std::optional<MusicToClient> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// FM: the songs of the area the client is in.
struct PROTOCOL_EXPORT SongListToClient
{
    QStringList songs;

    static std::optional<SongListToClient> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

} // namespace ao2
