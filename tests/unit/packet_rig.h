// AI-generated: written by Claude.
#pragma once

#include "akashi/authenticator.h"
#include "akashi/permissions.h"
#include "core/actions/character_actions.h"
#include "core/actions/evidence_actions.h"
#include "core/actions/ic_chat_actions.h"
#include "core/actions/judge_actions.h"
#include "core/actions/movement_actions.h"
#include "core/actions/music_actions.h"
#include "core/actions/ooc_chat_actions.h"
#include "core/area_overview.h"
#include "core/arup_broadcaster.h"
#include "core/auth_throttle.h"
#include "core/authenticator_registry.h"
#include "core/broadcaster.h"
#include "core/character_list.h"
#include "core/client_identity.h"
#include "core/client_login.h"
#include "core/client_session.h"
#include "core/command_service.h"
#include "core/events.h"
#include "core/list_sender.h"
#include "core/moderation_service.h"
#include "core/permission_registry.h"
#include "core/player_directory.h"
#include "core/player_list.h"
#include "core/scheduler.h"
#include "core/server_database.h"
#include "core/server_settings.h"
#include "core/setting_pages.h"
#include "core/text_filter_registry.h"
#include "log/log.h"
#include "log/text_log_writer.h"
#include "packets/packet_service.h"
#include "plugins/service_registry.h"
#include "settings/config_store.h"
#include "testtools/fake_connection.h"
#include "world/area.h"
#include "world/floodguard.h"
#include "world/floor.h"
#include "world/rule_registry.h"
#include "world/world.h"

#include <QSettings>
#include <QTemporaryDir>

#include <memory>

namespace tests {
namespace unittests {

// Takes one password, and remembers what it was asked.
class TestAuthenticator : public akashi::Authenticator
{
  public:
    QString systemId() const override { return QStringLiteral("password"); }
    void authenticate(const akashi::AuthRequest &f_request, std::function<void(const akashi::AuthOutcome &)> f_done) override
    {
        asked.append(f_request.args);
        akashi::AuthOutcome l_outcome;
        l_outcome.kind = f_request.args == QStringList("hunter2") ? akashi::AuthOutcome::Kind::Granted : akashi::AuthOutcome::Kind::Refused;
        f_done(l_outcome);
    }

    QList<QStringList> asked;
};

// The parts that packets work with, without a server and a network. There are
// two areas, "Basement" and "Courtroom", and everybody may do everything that
// is not in "refused".
struct PacketRig
{
    QTemporaryDir dir;
    akashi::ConfigStore config{dir.path()};
    ServerSettings settings{&config};
    akashi::ServiceRegistry services;
    akashi::RuleRegistry rules;
    QSettings areas_ini{dir.filePath("areas.ini"), QSettings::IniFormat};
    akashi::World world{&rules, &areas_ini};
    akashi::PlayerDirectory players;
    PlayerList player_list;
    akashi::CharacterList characters{{"Phoenix", "Edgeworth", "Maya"}};
    akashi::PermissionRegistry permissions;
    akashi::AuthenticatorRegistry authenticators;
    std::shared_ptr<TestAuthenticator> authenticator = std::make_shared<TestAuthenticator>();
    akashi::AuthThrottle throttle;
    akashi::TextFilterRegistry filters;
    akashi::Log log;
    akashi::TextLogWriter text_log{&log, akashi::TextLogWriter::Mode::Off, dir.filePath("logs")};
    const akashi::ServerDatabase database{akashi::Database::open(":memory:")};
    akashi::Scheduler scheduler;
    akashi::Floodguard floodguard;

    akashi::Actions actions{world, players, log};
    akashi::Broadcaster broadcaster{world, players, characters};
    akashi::Events events{world};
    akashi::ArupBroadcaster area_updates;
    akashi::AreaOverview overview{world, players, area_updates, settings};
    akashi::MovementActions movement{actions, players, world, characters, events, overview, broadcaster, settings};
    akashi::CharacterActions character_actions{actions, players, characters, broadcaster};
    akashi::OocChatActions ooc_chat{actions, world, players, filters, settings};
    akashi::PairGroups pair_groups{players, settings};
    akashi::IcChatActions ic_chat{actions, players, filters, settings, pair_groups, floodguard};
    akashi::EvidenceActions evidence{actions, players};
    akashi::MusicActions music{actions, world};
    akashi::JudgeActions judge{actions, players};
    akashi::CoreModerationService moderation{database, players, characters, scheduler, log, events};
    akashi::ClientLogin login{authenticators, throttle, log, settings};
    akashi::CommandService commands{{.players = &players, .settings = &settings, .services = &services}};
    akashi::SettingPages pages{config, commands};
    akashi::ListSender lists;
    akashi::PacketService packets;

    QList<akashi::FakeConnection *> connections;
    QList<akashi::ClientSession *> clients;
    // Permissions that nobody has.
    QStringList refused;

    PacketRig()
    {
        settings.declare();
        settings.server_nickname.set("Judge");
        settings.multiclient_limit.set(5);
        // Tests send faster than people.
        settings.packet_rate_limit_hard.set(0);
        settings.packet_rate_limit_soft.set(0);
        world.createFloor("Floor");
        world.renameArea(0, "Basement");
        world.createArea("Courtroom", 0);
        world.defaultFloor().music_ordered = {"== Music ==", "song1.opus", "song2.opus"};
        world.defaultFloor().music_songs = {{"song1.opus", {"song1.opus", "song1.opus", 0}}, {"song2.opus", {"song2.opus", "song2.opus", 0}}};
        players.setCapacity(5);
        authenticators.registerAuthenticator(authenticator, "test");
        authenticators.setActive("password");
        QStringList l_all;
        for (const akashi::permission::CatalogEntry &l_entry : akashi::permission::catalog()) {
            permissions.registerPermission({.id = l_entry.id});
            l_all.append(l_entry.id);
        }
        for (const QString &l_permission : std::as_const(l_all)) {
            permissions.registerGrantSource(l_permission, "test", [this, l_permission](const akashi::PermissionQuery &) { return !refused.contains(l_permission); }, "test", {l_permission});
        }
    }
    ~PacketRig() { qDeleteAll(clients); }

    // Somebody who has sent nothing yet. The number is their place in the list.
    int connectOne()
    {
        connections.append(new akashi::FakeConnection);
        connections.last()->setPeerAddress(QHostAddress(QStringLiteral("10.0.0.%1").arg(connections.size())));
        const akashi::ClientSession::Parts l_parts{.identity = {.world = &world, .characters = &characters, .permissions = &permissions, .authenticators = &authenticators, .settings = &settings}, .packets = &packets};
        clients.append(new akashi::ClientSession(l_parts, connections.last(), players.takeId()));
        person().ipid = QStringLiteral("ipid%1").arg(connections.size());
        players.addClient(&person());
        return clients.size() - 1;
    }

    // Somebody in the first area, without sending the packets for it.
    int joinOne(const QString &f_ooc_name = {})
    {
        const int l_client = connectOne();
        person().hwid = QStringLiteral("hwid%1").arg(connections.size());
        person().advanceStage(akashi::ClientPerson::Stage::Joined);
        player().setOocName(f_ooc_name);
        world.areaById(0)->enter(-1, player().id());
        return l_client;
    }

    akashi::ClientPerson &person(int f_client = -1) { return clients[f_client < 0 ? clients.size() - 1 : f_client]->person(); }
    akashi::ClientIdentity &player(int f_client = -1) { return *person(f_client).identities.first(); }
    bool isOpen(int f_client = 0) const { return connections[f_client]->isOpen(); }

    void send(const QString &f_header, const QStringList &f_fields = {}, int f_client = 0) { connections[f_client]->receive(akashi::Packet(f_header, f_fields)); }

    // Everything somebody got since the last time, like "CT|Judge|Hello.|1".
    QStringList got(int f_client = 0)
    {
        QStringList l_lines;
        for (const akashi::Packet &l_packet : std::as_const(connections[f_client]->written)) {
            l_lines.append((QStringList(l_packet.header()) + l_packet.fields()).join('|'));
        }
        connections[f_client]->written.clear();
        return l_lines;
    }
    // What the server says to somebody.
    static QString fromServer(const QString &f_text) { return "CT|Judge|" + f_text + "|1"; }
};

}
}
