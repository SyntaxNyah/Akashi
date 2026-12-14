#include "server_packets/music_packets.h"

#include "akashi/permissions.h"
#include "core/actions/movement_actions.h"
#include "core/actions/music_actions.h"
#include "core/client_identity.h"
#include "packets/packet_registry.h"
#include "protocol/ao2/music.h"
#include "protocol/ao2/names.h"
#include "server_packets/packet_helpers.h"
#include "world/area.h"
#include "world/floor.h"
#include "world/jukebox.h"
#include "world/world.h"

#include <functional>

namespace akashi::packets {

MusicPackets::MusicPackets(MusicActions &f_music_actions, MovementActions &f_movement_actions, const World &f_world) :
    m_music_actions(f_music_actions),
    m_movement_actions(f_movement_actions),
    m_world(f_world)
{}

void MusicPackets::registerIn(PacketRegistry &f_registry)
{
    const QString l_owner = QStringLiteral("core");
    f_registry.registerHandler({ao2::HEADER_MC, permission::user}, std::bind_front(&MusicPackets::pick, this), l_owner);
}

void MusicPackets::pick(const Packet &f_packet, ClientIdentity &f_identity) const
{
    const auto l_music = ao2::MusicToServer::read(f_packet);
    if (!l_music) {
        return;
    }
    if (f_identity.area()->jukebox()->hasSong(l_music->entry) || l_music->entry == ao2::STOP_MUSIC) {
        play(l_music->entry, l_music->effects.value_or(0), f_identity);
        return;
    }

    // What is no song is an area of their floor.
    const Floor *l_floor = m_world.floorById(m_world.floorIdForArea(f_identity.areaId()));
    const int l_index = m_world.areaNamesAround(f_identity.areaId()).indexOf(l_music->entry);
    if (l_floor && l_index >= 0 && l_index < l_floor->area_ids.size()) {
        replyWith(f_identity, m_movement_actions.changeArea(f_identity.actor(), {l_floor->area_ids[l_index]}));
    }
}

void MusicPackets::play(const QString &f_entry, int f_effects, ClientIdentity &f_identity) const
{
    const Area &l_area = *f_identity.area();
    // A category on the list has no file extension; picking one stops the music.
    const QString l_song = f_entry.contains(QLatin1Char('.')) ? f_entry : ao2::STOP_MUSIC;
    if (l_area.isJukeboxEnabled()) {
        f_identity.sendServerMessage(m_music_actions.request(f_identity.actor(), l_area.id(), {l_song, music::Source::List}).text);
        return;
    }
    // A name on the list may stand for another file.
    const auto l_info = l_area.jukebox()->songInfo(l_song);
    const Song l_play{.song = l_info ? l_info->real_name : l_song, .source = music::Source::List, .effects = f_effects};
    replyWith(f_identity, m_music_actions.play(f_identity.actor(), l_area.id(), l_play));
}

} // namespace akashi::packets
