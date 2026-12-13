#include "packets/handshake.h"

#include "akashi/area_rule.h"
#include "akashi/permissions.h"
#include "packets/packet_registry.h"
#include "protocol/ao2/handshake.h"
#include "protocol/ao2/judge.h"
#include "protocol/ao2/moderation.h"
#include "protocol/ao2/names.h"
#include "protocol/ao2/players.h"

#include <QCoreApplication>
#include <QRegularExpression>

namespace akashi {

namespace {

// The empty message for packets that carry no data the server reads.
class HelloHandler : public PacketHandler
{
  public:
    void handle(const Packet &f_packet, PacketContext &f_context) const override
    {
        const auto l_hello = ao2::HardwareToServer::read(f_packet);
        if (!l_hello) {
            return;
        }
        if (l_hello->hardware_id.isEmpty() || !f_context.hwid().isEmpty()) {
            // No double sending or empty HWIDs!
            f_context.sendPacket(ao2::DisconnectToClient{.reason = "A protocol error has been encountered. Packet : HI"}.write());
            f_context.closeConnection();
            return;
        }

        f_context.setHwid(l_hello->hardware_id);
        f_context.logConnectionAttempt();
        if (const auto l_ban = f_context.hardwareBan()) {
            const QString l_until = l_ban->permanent ? QStringLiteral("Permanently.")
                                                     : l_ban->end.toString("MM/dd/yyyy, hh:mm");
            f_context.sendPacket(ao2::DisconnectToClient{.reason = "Reason: " + l_ban->reason + "\nBan ID: " + QString::number(l_ban->id) + "\nUntil: " + l_until}.write());
            f_context.closeConnection();
            return;
        }

        f_context.sendPacket(ao2::SoftwareToClient{.player_id = f_context.sessionId(), .name = "akashi", .version = QCoreApplication::applicationVersion()}.write());
    }
};

class IdentifyHandler : public PacketHandler
{
  public:
    void handle(const Packet &f_packet, PacketContext &f_context) const override
    {
        const auto l_identify = ao2::SoftwareToServer::read(f_packet);
        if (!l_identify) {
            return;
        }
        if (f_context.isIdentified()) {
            // No double sending of the ID packet!
            f_context.sendPacket(ao2::DisconnectToClient{.reason = "A protocol error has been encountered. Packet : ID"}.write());
            f_context.closeConnection();
            return;
        }

        // Before the version is checked, so an old one gets the right message.
        if (const auto l_refusal = f_context.refuseClient(l_identify->name, l_identify->version)) {
            f_context.sendPacket(ao2::DisconnectToClient{.reason = *l_refusal}.write());
            f_context.closeConnection();
            return;
        }

        static const QRegularExpression l_version("\\b\\d+\\.\\d+\\.\\d+\\b");
        if (!l_version.match(l_identify->version).hasMatch()) {
            f_context.sendPacket(ao2::DisconnectToClient{.reason = "A protocol error has been encountered. Packet : ID\nVersion not recognised."}.write());
            f_context.closeConnection();
            return;
        }

        f_context.identify(l_identify->name, l_identify->version);

        f_context.sendPacket(ao2::PlayerCountToClient{.players = f_context.playerCount(), .max_players = f_context.maxPlayerCount(), .description = f_context.serverDescription()}.write());

        QStringList l_feature_list = serverFeatures();
        // The one auth token: which system the AUTH packet must name.
        // Static per boot, since the active system never changes while
        // running. auth_packet above is unrelated - it only says the
        // server sends AUTH verdicts.
        l_feature_list.append(QStringLiteral("auth_") + f_context.activeAuthSystemId());
        f_context.sendPacket(ao2::FeaturesToClient{.names = l_feature_list}.write());

        if (f_context.assetUrl().isValid()) {
            const QByteArray l_asset_url = f_context.assetUrl().toEncoded(QUrl::EncodeSpaces);
            f_context.sendPacket(ao2::AssetUrlToClient{.url = QString::fromUtf8(l_asset_url)}.write());
        }
    }
};

class ResourceCountHandler : public PacketHandler
{
  public:
    void handle(const Packet &f_packet, PacketContext &f_context) const override
    {
        Q_UNUSED(f_packet)
        // Evidence is not loaded during this part anymore, so the count is
        // always zero. The client only cares about what it gets from LE.
        f_context.sendPacket(ao2::ResourceCountToClient{.characters = static_cast<int>(f_context.characters().size()),
                                                        .music = static_cast<int>(f_context.floorAreaNames().size() + f_context.musicList().size())}
                                 .write());
    }
};

class CharacterListHandler : public PacketHandler
{
  public:
    void handle(const Packet &f_packet, PacketContext &f_context) const override
    {
        Q_UNUSED(f_packet)
        f_context.sendPacket(ao2::CharacterListToClient{.names = f_context.characters()}.write());
    }
};

class MusicListHandler : public PacketHandler
{
  public:
    void handle(const Packet &f_packet, PacketContext &f_context) const override
    {
        Q_UNUSED(f_packet)
        f_context.sendPacket(ao2::MusicListToClient{.entries = f_context.floorAreaNames() + f_context.musicList()}.write());
    }
};

static void sendTimer(PacketContext &f_context, int f_timer_id, const TimerSnapshot &f_timer)
{
    if (f_timer.running) {
        f_context.sendPacket(ao2::TimerToClient{.timer = f_timer_id, .action = ao2::TIMER_SHOW}.write());
        f_context.sendPacket(ao2::TimerToClient{.timer = f_timer_id, .action = ao2::TIMER_START, .milliseconds = f_timer.remaining_ms}.write());
    }
    else {
        f_context.sendPacket(ao2::TimerToClient{.timer = f_timer_id, .action = ao2::TIMER_HIDE}.write());
    }
}

// Shows a new player the game, up to the end of the loading screen.
static void showGame(PacketContext &f_context)
{
    f_context.announceCharsTaken();

    // The area's state (evidence, penalties, background, timers, music,
    // floor map) reaches the client through the player_joined after-rules.
    f_context.runAfterRule(AreaEvents::PlayerJoined, {{QStringLiteral("from_area"), -1}, {QStringLiteral("from_floor"), -1}});

    sendTimer(f_context, 0, f_context.globalTimer());
    // Here lies OPPASS, the genius of FanatSors who send the modpass to everyone in plain text.
    f_context.sendPacket(ao2::JoinToClient{}.write());
}

class JoinHandler : public PacketHandler
{
  public:
    void handle(const Packet &f_packet, PacketContext &f_context) const override
    {
        Q_UNUSED(f_packet)
        if (f_context.hwid().isEmpty()) {
            // No early connecting!
            f_context.closeConnection();
            return;
        }

        if (f_context.isJoined()) {
            return;
        }

        // Leaving out the version is no way around the minimum.
        if (const auto l_refusal = f_context.isIdentified() ? std::nullopt : f_context.refuseClient({}, {})) {
            f_context.sendPacket(ao2::DisconnectToClient{.reason = *l_refusal}.write());
            f_context.closeConnection();
            return;
        }

        // A blocking server_joined rule turns the connection away like a
        // ban does: reason shown, never counted as joined.
        if (auto l_block = f_context.checkBeforeRule(AreaEvents::ServerJoined, {})) {
            f_context.sendPacket(ao2::DisconnectToClient{.reason = *l_block}.write());
            f_context.closeConnection();
            return;
        }

        f_context.markJoined();
        showGame(f_context);

        f_context.sendServerMessage("=== MOTD ===\r\n" + f_context.motd() + "\r\n=============");

        // Once per session, unlike player_joined which fires on every area entry.
        f_context.runAfterRule(AreaEvents::ServerJoined, {});

        f_context.finishJoin();
        // Tell everyone there is a new player.
        f_context.broadcastPlayerCount();
    }
};

// AP: the person wants to play one more player. They are known already, so it
// skips the checks and the greeting of joining.
class AddPlayerHandler : public PacketHandler
{
  public:
    void handle(const Packet &, PacketContext &f_context) const override
    {
        if (!f_context.addPlayer()) {
            return;
        }
        showGame(f_context);
        f_context.finishJoin();
        f_context.broadcastPlayerCount();
    }
};

class RemovePlayerHandler : public PacketHandler
{
  public:
    void handle(const Packet &, PacketContext &f_context) const override
    {
        f_context.removePlayer();
    }
};

class CharacterSelectHandler : public PacketHandler
{
  public:
    void handle(const Packet &f_packet, PacketContext &f_context) const override
    {
        const auto l_select = ao2::CharacterToServer::read(f_packet);
        if (!l_select) {
            return;
        }
        if (l_select->character < -1 || l_select->character > f_context.characters().size() - 1) {
            // The connection closes, but the selection below still runs, like it always has.
            f_context.sendPacket(ao2::KickToClient{.reason = "A protocol error has been encountered.Packet : CC\nCharacter ID out of range."}.write());
            f_context.closeConnection();
        }

        f_context.selectCharacter(l_select->character);
    }
};

// CH: the keepalive; the client measures its ping on the answer.
class KeepaliveHandler : public PacketHandler
{
  public:
    void handle(const Packet &f_packet, PacketContext &f_context) const override
    {
        Q_UNUSED(f_packet)
        f_context.sendPacket(ao2::KeepaliveToClient{}.write());
    }
};

class CharacterPasswordHandler : public PacketHandler
{
  public:
    void handle(const Packet &f_packet, PacketContext &f_context) const override
    {
        const auto l_password = ao2::CharacterPasswordToServer::read(f_packet);
        if (!l_password) {
            return;
        }
        f_context.setCharacterPassword(l_password->password);
    }
};

} // namespace

QStringList serverFeatures()
{
    return {
        "noencryption", "yellowtext", "prezoom",
        "flipping", "customobjections", "fastloading",
        "deskmod", "evidence", "cccc_ic_support",
        "arup", "casing_alerts", "modcall_reason",
        "looping_sfx", "additive", "effects",
        "y_offset", "expanded_desk_mods", "auth_packet", "custom_blips",
        // Not from AO2: CMD and CML, and AP and RP.
        "command_packets", "several_players"};
}

void registerHandshakePackets(PacketRegistry &f_handlers)
{
    const QString l_owner = QStringLiteral("core");

    // The handshake surface is the only one open to a fresh connection;
    // everything past RD requires the user tier.
    f_handlers.registerHandler({ao2::HEADER_HI, permission::none}, std::make_shared<HelloHandler>(), l_owner);
    f_handlers.registerHandler({ao2::HEADER_ID, permission::none}, std::make_shared<IdentifyHandler>(), l_owner);
    f_handlers.registerHandler({ao2::HEADER_ASKCHAA, permission::none}, std::make_shared<ResourceCountHandler>(), l_owner);
    f_handlers.registerHandler({ao2::HEADER_RC, permission::none}, std::make_shared<CharacterListHandler>(), l_owner);
    f_handlers.registerHandler({ao2::HEADER_RM, permission::none}, std::make_shared<MusicListHandler>(), l_owner);
    f_handlers.registerHandler({ao2::HEADER_RD, permission::none}, std::make_shared<JoinHandler>(), l_owner);
    f_handlers.registerHandler({ao2::HEADER_CC, permission::user}, std::make_shared<CharacterSelectHandler>(), l_owner);
    f_handlers.registerHandler({ao2::HEADER_AP, permission::user}, std::make_shared<AddPlayerHandler>(), l_owner);
    f_handlers.registerHandler({ao2::HEADER_RP, permission::user}, std::make_shared<RemovePlayerHandler>(), l_owner);
    f_handlers.registerHandler({ao2::HEADER_CH, permission::none}, std::make_shared<KeepaliveHandler>(), l_owner);
    f_handlers.registerHandler({ao2::HEADER_PW, permission::user}, std::make_shared<CharacterPasswordHandler>(), l_owner);
}

} // namespace akashi
