// AI-generated: written by Claude.
#include "core/area_overview.h"

#include "core/actions/evidence_actions.h"
#include "core/arup_broadcaster.h"
#include "core/client_identity.h"
#include "core/player_directory.h"
#include "core/server_message.h"
#include "core/server_settings.h"
#include "protocol/ao2/chat.h"
#include "protocol/ao2/judge.h"
#include "protocol/ao2/music.h"
#include "world/area.h"
#include "world/jukebox.h"
#include "world/world.h"

namespace akashi {

AreaOverview::AreaOverview(const World &f_world, const PlayerDirectory &f_players, const ArupBroadcaster &f_area_updates, const ServerSettings &f_settings) :
    m_world(f_world),
    m_players(f_players),
    m_area_updates(f_area_updates),
    m_settings(f_settings)
{}

void AreaOverview::show(ClientIdentity &f_identity, int f_from_floor) const
{
    const Area &l_area = *f_identity.area();
    const QList<int> l_there = l_area.identities();
    for (const int l_id : l_there) {
        ClientIdentity *l_other = m_players.identityById(l_id);
        if (l_other && l_other != &f_identity) {
            l_other->sendPacket(evidenceList(l_area, *l_other));
        }
    }
    const QList<Packet> l_packets = packetsFor(f_identity, f_from_floor);
    for (const Packet &l_packet : l_packets) {
        f_identity.sendPacket(l_packet);
    }
}

// The clients get them in this order.
QList<Packet> AreaOverview::packetsFor(const ClientIdentity &f_identity, int f_from_floor) const
{
    const Area &l_area = *f_identity.area();
    QList<Packet> l_packets{
        evidenceList(l_area, f_identity),
        ao2::PenaltyToClient{.bar = 1, .value = l_area.defHP()}.write(),
        ao2::PenaltyToClient{.bar = 2, .value = l_area.proHP()}.write(),
        ao2::BackgroundToClient{.background = l_area.background(), .position = l_area.side()}.write()};

    int l_number = 0;
    for (const Countdown &l_timer : l_area.timers()) {
        ++l_number;
        if (l_timer.isRunning()) {
            l_packets << ao2::TimerToClient{.timer = l_number, .action = ao2::TIMER_SHOW}.write()
                      << ao2::TimerToClient{.timer = l_number, .action = ao2::TIMER_START, .milliseconds = int(l_timer.remaining())}.write();
        }
        else {
            l_packets << ao2::TimerToClient{.timer = l_number, .action = ao2::TIMER_HIDE}.write();
        }
    }

    l_packets << ao2::SongListToClient{.songs = l_area.jukebox()->resolvedList()}.write()
              << ao2::MusicToClient{.song = l_area.currentAmbience(), .showname = m_settings.nickname(), .loops = true, .channel = 1}.write()
              << ao2::MusicToClient{.song = l_area.currentMusic(), .showname = m_settings.nickname(), .loops = true}.write();

    if (l_area.floorId() != f_from_floor) {
        l_packets << ao2::AreaListToClient{.names = m_world.areaNamesAround(l_area.id())}.write()
                  << m_area_updates.fullArup(l_area.floorId());
    }
    if (l_area.sendAreaMessageOnJoin()) {
        l_packets << serverMessage(m_settings, l_area.areaMessage());
    }
    if (l_area.lockState() == Area::LockState::Spectatable) {
        l_packets << serverMessage(m_settings, QStringLiteral("Area %1 is spectate-only; to chat IC you will need to be invited by the CM.").arg(m_world.areaName(l_area.id())));
    }
    return l_packets;
}

} // namespace akashi
