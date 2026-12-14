#include "server_packets/join_packets.h"

#include "akashi/area_rule.h"
#include "akashi/permissions.h"
#include "core/actions/character_actions.h"
#include "core/actions/movement_actions.h"
#include "core/area_rules.h"
#include "core/arup_broadcaster.h"
#include "core/broadcaster.h"
#include "core/character_list.h"
#include "core/client_identity.h"
#include "core/client_person.h"
#include "core/player_directory.h"
#include "core/player_list.h"
#include "core/server_settings.h"
#include "packets/packet_registry.h"
#include "protocol/ao2/handshake.h"
#include "protocol/ao2/judge.h"
#include "protocol/ao2/moderation.h"
#include "protocol/ao2/names.h"
#include "protocol/ao2/players.h"
#include "server_packets/packet_helpers.h"
#include "world/area.h"
#include "world/countdown.h"
#include "world/world.h"

#include <functional>

namespace akashi::packets {

JoinPackets::JoinPackets(const ServerSettings &f_settings, const CharacterList &f_characters, const World &f_world, PlayerDirectory &f_players, const AreaRules &f_area_rules, const Broadcaster &f_broadcaster, ArupBroadcaster &f_area_updates, PlayerList &f_player_list, const MovementActions &f_movement_actions, CharacterActions &f_character_actions) :
    m_settings(f_settings),
    m_characters(f_characters),
    m_world(f_world),
    m_players(f_players),
    m_area_rules(f_area_rules),
    m_broadcaster(f_broadcaster),
    m_area_updates(f_area_updates),
    m_player_list(f_player_list),
    m_movement_actions(f_movement_actions),
    m_character_actions(f_character_actions)
{}

void JoinPackets::registerIn(PacketRegistry &f_registry)
{
    const QString l_owner = QStringLiteral("core");
    f_registry.registerHandler({ao2::HEADER_RD, permission::none}, std::bind_front(&JoinPackets::join, this), l_owner);
    f_registry.registerHandler({ao2::HEADER_CC, permission::user}, std::bind_front(&JoinPackets::selectCharacter, this), l_owner);
    f_registry.registerHandler({ao2::HEADER_AP, permission::user}, std::bind_front(&JoinPackets::addPlayer, this), l_owner);
    f_registry.registerHandler({ao2::HEADER_RP, permission::user}, std::bind_front(&JoinPackets::removePlayer, this), l_owner);
}

static void sendTimer(ClientIdentity &f_identity, int f_timer_id, const Countdown &f_timer)
{
    if (!f_timer.isRunning()) {
        f_identity.sendPacket(ao2::TimerToClient{.timer = f_timer_id, .action = ao2::TIMER_HIDE}.write());
        return;
    }
    f_identity.sendPacket(ao2::TimerToClient{.timer = f_timer_id, .action = ao2::TIMER_SHOW}.write());
    f_identity.sendPacket(ao2::TimerToClient{.timer = f_timer_id, .action = ao2::TIMER_START, .milliseconds = int(f_timer.remaining())}.write());
}

void JoinPackets::showGame(ClientIdentity &f_identity) const
{
    m_broadcaster.takenCharacters(*f_identity.area());

    // The area's state (evidence, penalties, background, timers, music,
    // floor map) reaches the client through the player_joined after-rules.
    m_area_rules.tell(f_identity, AreaEvents::PlayerJoined, {{QStringLiteral("from_area"), -1}, {QStringLiteral("from_floor"), -1}});

    sendTimer(f_identity, 0, m_world.timer());
    // Here lies OPPASS, the genius of FanatSors who send the modpass to everyone in plain text.
    f_identity.sendPacket(ao2::JoinToClient{}.write());
}

void JoinPackets::enter(ClientIdentity &f_identity) const
{
    f_identity.area()->enter(-1, f_identity.id());
    m_player_list.addIdentity(&f_identity);
    // Tell everyone there is a new player.
    m_area_updates.broadcastNow(ArupBroadcaster::Type::PlayerCount);
}

void JoinPackets::join(const Packet &, ClientIdentity &f_identity) const
{
    ClientPerson &l_person = f_identity.person();
    if (l_person.hwid.isEmpty()) {
        // No early connecting!
        l_person.closeConnection();
        return;
    }
    if (l_person.isJoined()) {
        return;
    }

    // Leaving out the version is no way around the minimum.
    if (const auto l_refusal = l_person.isIdentified() ? std::nullopt : refusalFor(m_settings, {}, {})) {
        turnAway(f_identity, *l_refusal);
        return;
    }

    // A blocking server_joined rule turns the connection away like a
    // ban does: reason shown, never counted as joined.
    if (const auto l_block = m_area_rules.check(f_identity, AreaEvents::ServerJoined)) {
        turnAway(f_identity, *l_block);
        return;
    }

    l_person.advanceStage(ClientPerson::Stage::Joined);
    showGame(f_identity);
    f_identity.sendServerMessage("=== MOTD ===\r\n" + m_settings.motd() + "\r\n=============");

    // Once per connection, unlike player_joined which fires on every area entry.
    m_area_rules.tell(f_identity, AreaEvents::ServerJoined);
    enter(f_identity);
}

// They are known already, so this skips the checks and the greeting of joining.
void JoinPackets::addPlayer(const Packet &, ClientIdentity &f_identity) const
{
    ClientPerson &l_person = f_identity.person();
    const auto l_refuse = [&f_identity](const QString &f_reason) { f_identity.sendPacket(ao2::AddPlayerToClient{.refusal = f_reason}.write()); };
    // Counts like another connection from the same address.
    if (m_players.sameIpCount(l_person.address) >= m_settings.multiclient_limit() && !l_person.address.isLoopback()) {
        l_refuse("You already have as many players here as this server allows.");
        return;
    }
    const int l_id = m_players.takeId();
    if (l_id < 0) {
        l_refuse("The server is full.");
        return;
    }

    ClientIdentity &l_new = f_identity.addAnother(l_id);
    l_person.active_identity = &l_new;
    m_players.addIdentity(&l_new);
    // The answer still goes to the one that asked.
    f_identity.sendPacket(ao2::AddPlayerToClient{.player_id = l_id}.write());
    showGame(l_new);
    enter(l_new);
}

void JoinPackets::removePlayer(const Packet &, ClientIdentity &f_identity) const
{
    ClientPerson &l_person = f_identity.person();
    // The first one goes with the connection.
    if (&f_identity == l_person.identities.first()) {
        return;
    }
    m_movement_actions.leave(f_identity);
    m_player_list.removeIdentity(&f_identity);
    m_players.removeIdentity(&f_identity);
    l_person.identities.removeOne(&f_identity);
    l_person.active_identity = l_person.identities.first();
    f_identity.deleteLater();
}

void JoinPackets::selectCharacter(const Packet &f_packet, ClientIdentity &f_identity) const
{
    const auto l_select = ao2::CharacterToServer::read(f_packet);
    if (!l_select) {
        return;
    }
    if (l_select->character < -1 || l_select->character >= m_characters.names().size()) {
        // The connection closes, but the selection below still runs, like it always has.
        f_identity.sendPacket(ao2::KickToClient{.reason = "A protocol error has been encountered.Packet : CC\nCharacter ID out of range."}.write());
        f_identity.person().closeConnection();
    }

    // A rule says why not. When somebody else has the character, the client
    // just stays in its character list.
    replyWith(f_identity, m_character_actions.change(f_identity.actor(), f_identity.areaId(), {l_select->character}));
}

} // namespace akashi::packets
