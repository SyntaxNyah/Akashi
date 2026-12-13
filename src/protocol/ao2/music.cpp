#include "protocol/ao2/music.h"

#include "ao2/values.h"
#include "protocol/ao2/names.h"

namespace ao2 {

std::optional<MusicToServer> MusicToServer::read(const akashi::Packet &f_packet)
{
    if (f_packet.fieldCount() < 2) {
        return std::nullopt;
    }
    MusicToServer l_packet;
    l_packet.entry = f_packet.field(0);
    l_packet.character = number(f_packet, 1, -1);
    if (f_packet.fieldCount() > 2) {
        l_packet.showname = f_packet.field(2);
    }
    if (f_packet.fieldCount() > 3) {
        l_packet.effects = number(f_packet, 3, 0);
    }
    return l_packet;
}

akashi::Packet MusicToServer::write() const
{
    QStringList l_fields = {entry, QString::number(character)};
    // Values are read by position, so the first missing one ends the packet.
    if (showname) {
        l_fields.append(*showname);
    }
    if (showname && effects) {
        l_fields.append(QString::number(*effects));
    }
    return akashi::Packet(QLatin1String(HEADER_MC), l_fields);
}

std::optional<MusicToClient> MusicToClient::read(const akashi::Packet &f_packet)
{
    if (f_packet.fieldCount() < 2) {
        return std::nullopt;
    }
    MusicToClient l_packet;
    l_packet.song = f_packet.field(0);
    l_packet.character = number(f_packet, 1, -1);
    if (f_packet.fieldCount() > 2) {
        l_packet.showname = f_packet.field(2);
    }
    if (f_packet.fieldCount() > 3) {
        l_packet.loops = f_packet.field(3) == QStringLiteral("1");
    }
    if (f_packet.fieldCount() > 4) {
        l_packet.channel = number(f_packet, 4, 0);
    }
    if (f_packet.fieldCount() > 5) {
        l_packet.effects = number(f_packet, 5, 0);
    }
    return l_packet;
}

akashi::Packet MusicToClient::write() const
{
    QStringList l_fields = {song, QString::number(character)};
    // Values are read by position, so the first missing one ends the packet.
    if (showname) {
        l_fields.append(*showname);
    }
    if (showname && loops) {
        l_fields.append(flag(*loops));
    }
    if (showname && loops && channel) {
        l_fields.append(QString::number(*channel));
    }
    if (showname && loops && channel && effects) {
        l_fields.append(QString::number(*effects));
    }
    return akashi::Packet(QLatin1String(HEADER_MC), l_fields);
}

std::optional<SongListToClient> SongListToClient::read(const akashi::Packet &f_packet)
{
    SongListToClient l_packet;
    l_packet.songs = f_packet.fields();
    return l_packet;
}

akashi::Packet SongListToClient::write() const
{
    return akashi::Packet(QLatin1String(HEADER_FM), songs);
}

} // namespace ao2
