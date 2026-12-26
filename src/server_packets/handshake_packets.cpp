#include "server_packets/handshake_packets.h"

#include "akashi/log_event.h"
#include "akashi/permissions.h"
#include "core/authenticator_registry.h"
#include "core/ban_store.h"
#include "core/character_list.h"
#include "core/client_identity.h"
#include "core/client_person.h"
#include "core/moderation_service.h"
#include "core/pair_groups.h"
#include "core/player_directory.h"
#include "core/server_settings.h"
#include "log/log.h"
#include "packets/packet_registry.h"
#include "protocol/ao2/handshake.h"
#include "protocol/ao2/judge.h"
#include "protocol/ao2/moderation.h"
#include "protocol/ao2/names.h"
#include "server_packets/packet_helpers.h"
#include "world/floor.h"
#include "world/world.h"

#include <QCoreApplication>
#include <QRegularExpression>
#include <QUrl>

#include <functional>

namespace akashi::packets {

// What the server can do besides the one login system that runs.
static QStringList serverFeatures(const PairGroups &f_pair_groups)
{
    return QStringList{
               "noencryption", "yellowtext", "prezoom",
               "flipping", "customobjections", "fastloading",
               "deskmod", "evidence", "cccc_ic_support",
               "arup", "casing_alerts", "modcall_reason",
               "looping_sfx", "additive", "effects",
               "y_offset", "expanded_desk_mods", "auth_packet", "custom_blips",
               // Not from AO2: CMD and CML, AP and RP, STL, and MEX.
               "command_packets", "several_players", "settings_list", "message_extras"} +
           f_pair_groups.features();
}

HandshakePackets::HandshakePackets(const ServerSettings &f_settings, const CharacterList &f_characters, const World &f_world, const PlayerDirectory &f_players, const BanStore &f_bans, const AuthenticatorRegistry &f_authenticators, CoreModerationService &f_moderation, const PairGroups &f_pair_groups, Log &f_log) :
    m_settings(f_settings),
    m_characters(f_characters),
    m_world(f_world),
    m_players(f_players),
    m_bans(f_bans),
    m_authenticators(f_authenticators),
    m_moderation(f_moderation),
    m_pair_groups(f_pair_groups),
    m_log(f_log)
{}

void HandshakePackets::registerIn(PacketRegistry &f_registry)
{
    const QString l_owner = QStringLiteral("core");
    f_registry.registerHandler({ao2::HEADER_HI, permission::none}, std::bind_front(&HandshakePackets::hello, this), l_owner);
    f_registry.registerHandler({ao2::HEADER_ID, permission::none}, std::bind_front(&HandshakePackets::identify, this), l_owner);
    f_registry.registerHandler({ao2::HEADER_ASKCHAA, permission::none}, std::bind_front(&HandshakePackets::countResources, this), l_owner);
    f_registry.registerHandler({ao2::HEADER_RC, permission::none}, std::bind_front(&HandshakePackets::listCharacters, this), l_owner);
    f_registry.registerHandler({ao2::HEADER_RM, permission::none}, std::bind_front(&HandshakePackets::listMusic, this), l_owner);
    f_registry.registerHandler({ao2::HEADER_CH, permission::none}, std::bind_front(&HandshakePackets::keepAlive, this), l_owner);
}

void HandshakePackets::hello(const Packet &f_packet, ClientIdentity &f_identity) const
{
    const auto l_hello = ao2::HardwareToServer::read(f_packet);
    if (!l_hello) {
        return;
    }
    ClientPerson &l_person = f_identity.person();
    if (l_hello->hardware_id.isEmpty() || !l_person.hwid.isEmpty()) {
        // No double sending or empty HWIDs!
        turnAway(f_identity, "A protocol error has been encountered. Packet : HI");
        return;
    }

    l_person.setHwid(l_hello->hardware_id);
    // Those that are stored for the address are there since the connection.
    m_moderation.applyStoredSanctions(l_person);
    m_log.add(LogEvent{.type = log_type::Connect, .ipid = l_person.ipid, .target_ipid = l_person.address.toString(), .hwid = l_person.hwid});
    if (const auto l_ban = m_bans.activeByHwid(l_person.hwid)) {
        turnAway(f_identity, "Reason: " + l_ban->reason + "\nBan ID: " + QString::number(l_ban->id) + "\nUntil: " + l_ban->untilText(QStringLiteral("Permanently.")));
        return;
    }

    f_identity.sendPacket(ao2::SoftwareToClient{.player_id = l_person.sessionId(), .name = "akashi", .version = QCoreApplication::applicationVersion()}.write());
}

void HandshakePackets::identify(const Packet &f_packet, ClientIdentity &f_identity) const
{
    const auto l_identify = ao2::SoftwareToServer::read(f_packet);
    if (!l_identify) {
        return;
    }
    ClientPerson &l_person = f_identity.person();
    if (l_person.isIdentified()) {
        // No double sending of the ID packet!
        turnAway(f_identity, "A protocol error has been encountered. Packet : ID");
        return;
    }

    // Before the version is checked, so an old one gets the right message.
    if (const auto l_refusal = refusalFor(m_settings, l_identify->name, l_identify->version)) {
        turnAway(f_identity, *l_refusal);
        return;
    }

    static const QRegularExpression s_version("\\b\\d+\\.\\d+\\.\\d+\\b");
    if (!s_version.match(l_identify->version).hasMatch()) {
        turnAway(f_identity, "A protocol error has been encountered. Packet : ID\nVersion not recognised.");
        return;
    }

    // Clients can write anything here, and moderators get to see it.
    static const int s_longest = 24;
    l_person.software = l_identify->name.simplified().left(s_longest) + QLatin1Char(' ') + l_identify->version.simplified().left(s_longest);
    l_person.advanceStage(ClientPerson::Stage::Identified);

    f_identity.sendPacket(ao2::PlayerCountToClient{.players = m_players.joinedCount(), .max_players = m_settings.max_players(), .description = m_settings.server_description()}.write());

    // AUTH has to name the system that runs, and it stays the same until the
    // server stops. "auth_packet" only says that the server answers with AUTH.
    f_identity.sendPacket(ao2::FeaturesToClient{.names = serverFeatures(m_pair_groups) + QStringList{QStringLiteral("auth_") + m_authenticators.activeId()}}.write());

    if (const QUrl l_assets = m_settings.assetUrl(); l_assets.isValid()) {
        f_identity.sendPacket(ao2::AssetUrlToClient{.url = QString::fromUtf8(l_assets.toEncoded(QUrl::EncodeSpaces))}.write());
    }
}

void HandshakePackets::countResources(const Packet &, ClientIdentity &f_identity) const
{
    // Evidence is not loaded during this part anymore, so the count is
    // always zero. The client only cares about what it gets from LE.
    f_identity.sendPacket(ao2::ResourceCountToClient{.characters = static_cast<int>(m_characters.names().size()), .music = static_cast<int>(musicList(f_identity).size())}.write());
}

void HandshakePackets::listCharacters(const Packet &, ClientIdentity &f_identity) const
{
    f_identity.sendPacket(ao2::CharacterListToClient{.names = m_characters.names()}.write());
}

void HandshakePackets::listMusic(const Packet &, ClientIdentity &f_identity) const
{
    f_identity.sendPacket(ao2::MusicListToClient{.entries = musicList(f_identity)}.write());
}

QStringList HandshakePackets::musicList(const ClientIdentity &f_identity) const
{
    return m_world.areaNamesAround(f_identity.areaId()) + m_world.defaultFloor().music_ordered;
}

// The client measures its ping on the answer.
void HandshakePackets::keepAlive(const Packet &, ClientIdentity &f_identity) const { f_identity.sendPacket(ao2::KeepaliveToClient{}.write()); }

} // namespace akashi::packets
