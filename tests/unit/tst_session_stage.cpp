// AI-generated: written by Claude.
#include "akashi/permissions.h"
#include "core/actions/movement_actions.h"
#include "core/area_overview.h"
#include "core/arup_broadcaster.h"
#include "core/authenticator_registry.h"
#include "core/broadcaster.h"
#include "core/character_list.h"
#include "core/client_session.h"
#include "core/events.h"
#include "core/permission_registry.h"
#include "core/player_directory.h"
#include "core/server_settings.h"
#include "log/log.h"
#include "settings/config_store.h"
#include "testtools/fake_connection.h"
#include "world/rule_registry.h"
#include "world/world.h"

#include <QSettings>
#include <QTemporaryDir>
#include <QTest>

#include <algorithm>

using akashi::FakeConnection;

using Stage = akashi::ClientPerson::Stage;

class tst_SessionStage : public QObject
{
    Q_OBJECT

  private Q_SLOTS:
    void startsConnected();
    void advancesForward();
    void neverMovesBackward();
    void equalStageIsANoOp();
    void skipsStraightToJoined();
    void aWorldIsEnoughToWalkAround();
};

void tst_SessionStage::startsConnected()
{
    akashi::ClientSession l_session({}, new FakeConnection(true), 1);

    QCOMPARE(l_session.person().stage(), Stage::Connected);
    QVERIFY(!l_session.person().isIdentified());
    QVERIFY(!l_session.person().isJoined());
}

void tst_SessionStage::advancesForward()
{
    akashi::ClientSession l_session({}, new FakeConnection(true), 1);

    l_session.person().advanceStage(Stage::Identified);
    QCOMPARE(l_session.person().stage(), Stage::Identified);
    QVERIFY(l_session.person().isIdentified());
    QVERIFY(!l_session.person().isJoined());

    l_session.person().advanceStage(Stage::Joined);
    QCOMPARE(l_session.person().stage(), Stage::Joined);
    QVERIFY(l_session.person().isIdentified());
    QVERIFY(l_session.person().isJoined());
}

void tst_SessionStage::neverMovesBackward()
{
    akashi::ClientSession l_session({}, new FakeConnection(true), 1);
    l_session.person().advanceStage(Stage::Joined);

    l_session.person().advanceStage(Stage::Identified);
    QCOMPARE(l_session.person().stage(), Stage::Joined);

    l_session.person().advanceStage(Stage::Connected);
    QCOMPARE(l_session.person().stage(), Stage::Joined);
    QVERIFY(l_session.person().isIdentified());
    QVERIFY(l_session.person().isJoined());
}

void tst_SessionStage::equalStageIsANoOp()
{
    akashi::ClientSession l_session({}, new FakeConnection(true), 1);
    l_session.person().advanceStage(Stage::Identified);

    l_session.person().advanceStage(Stage::Identified);
    QCOMPARE(l_session.person().stage(), Stage::Identified);
}

void tst_SessionStage::skipsStraightToJoined()
{
    akashi::ClientSession l_session({}, new FakeConnection(true), 1);

    l_session.person().advanceStage(Stage::Joined);
    QCOMPARE(l_session.person().stage(), Stage::Joined);
    QVERIFY(l_session.person().isIdentified());
    QVERIFY(l_session.person().isJoined());
}

void tst_SessionStage::aWorldIsEnoughToWalkAround()
{
    // No Server here, only the parts that moving needs.
    akashi::RuleRegistry l_rules;
    QSettings l_areas_ini(QStringLiteral("tst_session_blank_areas.ini"), QSettings::IniFormat);
    akashi::World l_world(&l_rules, &l_areas_ini);
    l_world.createFloor("Floor");
    const int l_second = l_world.createArea("Second", 0);
    akashi::PlayerDirectory l_players;
    l_players.setCapacity(2);
    akashi::CharacterList l_characters{{"Phoenix"}};
    akashi::Broadcaster l_broadcaster(l_world, l_players, l_characters);
    QTemporaryDir l_dir;
    akashi::ConfigStore l_config(l_dir.path());
    ServerSettings l_settings(&l_config);
    QVERIFY(l_settings.declare());
    akashi::PermissionRegistry l_permissions;
    akashi::AuthenticatorRegistry l_authenticators;
    akashi::Log l_log;
    const akashi::Events l_events(l_world);
    const akashi::ArupBroadcaster l_area_updates;
    const akashi::AreaOverview l_overview(l_world, l_players, l_area_updates, l_settings);
    akashi::Actions l_actions(l_world, l_players, l_log);
    akashi::MovementActions l_movement(l_actions, l_players, l_world, l_characters, l_events, l_overview, l_broadcaster, l_settings);

    const akashi::ClientSession::Parts l_parts{.identity = {.world = &l_world, .characters = &l_characters, .permissions = &l_permissions, .authenticators = &l_authenticators, .settings = &l_settings}};
    auto *l_connection = new FakeConnection(true);
    akashi::ClientSession l_session(l_parts, l_connection, l_players.takeId());
    l_players.addClient(&l_session.person());
    l_session.identity().setAreaId(0);
    l_world.areaById(0)->enter(-1, 0);
    l_session.person().advanceStage(Stage::Joined);
    QCOMPARE(l_players.joinedCount(), 1);

    const akashi::Outcome l_refused = l_movement.changeArea(l_session.identity().actor(), {l_second});
    QCOMPARE(l_session.identity().areaId(), 0);
    QVERIFY(l_refused.text.contains("is locked"));

    QVERIFY(l_permissions.registerPermission({.id = akashi::permission::area_enter}));
    QVERIFY(l_permissions.addGrant({akashi::permission::area_enter, akashi::Audience::everyone(), akashi::GrantScope::Server, -1, "core"}));
    l_movement.changeArea(l_session.identity().actor(), {l_second});
    QCOMPARE(l_session.identity().areaId(), l_second);
    QVERIFY(l_world.areaById(0)->identities().isEmpty());
    QCOMPARE(l_world.areaById(l_second)->identities(), QVector<int>{0});
    QVERIFY(std::ranges::any_of(l_connection->written, [](const akashi::Packet &f_packet) { return f_packet.header() == "CT" && f_packet.field(1).contains("Second"); }));

    l_movement.leave(l_session.identity());
    QVERIFY(l_world.areaById(l_second)->identities().isEmpty());
}

QTEST_MAIN(tst_SessionStage)
#include "tst_session_stage.moc"
