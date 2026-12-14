// AI-generated: written by Claude.
#include "akashi/permissions.h"
#include "core/actions/character_actions.h"
#include "core/actions/movement_actions.h"
#include "core/area_overview.h"
#include "core/arup_broadcaster.h"
#include "core/authenticator_registry.h"
#include "core/broadcaster.h"
#include "core/character_list.h"
#include "core/client_identity.h"
#include "core/client_session.h"
#include "core/events.h"
#include "core/permission_registry.h"
#include "core/player_directory.h"
#include "core/server_settings.h"
#include "log/log.h"
#include "settings/config_store.h"
#include "testtools/fake_connection.h"
#include "world/area.h"
#include "world/floor.h"
#include "world/rule_registry.h"
#include "world/world.h"

#include <QRegularExpression>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>

using akashi::ActionInfo;
using akashi::Area;
using akashi::ClientIdentity;
using akashi::Outcome;
using akashi::Refusal;

namespace tests {
namespace unittests {

// Anna plays Phoenix and Bob plays Maya in the first area, Cleo plays Phoenix
// in the second one.
struct Rig
{
    QTemporaryDir dir;
    akashi::ConfigStore config{dir.path()};
    ServerSettings settings{&config};
    akashi::RuleRegistry rules;
    QSettings areas_ini{QStringLiteral("tst_movement_blank_areas.ini"), QSettings::IniFormat};
    akashi::World world{&rules, &areas_ini};
    akashi::PlayerDirectory players;
    akashi::CharacterList characters{{"Phoenix", "Maya", "Edgeworth"}};
    akashi::Broadcaster broadcaster{world, players, characters};
    akashi::PermissionRegistry permissions;
    akashi::AuthenticatorRegistry authenticators;
    akashi::Log log;
    akashi::Actions actions{world, players, log};
    akashi::Events events{world};
    akashi::ArupBroadcaster area_updates;
    akashi::AreaOverview overview{world, players, area_updates, settings};
    akashi::MovementActions movement{actions, players, world, characters, events, overview, broadcaster, settings};
    akashi::CharacterActions character{actions, players, characters, broadcaster};
    QList<akashi::FakeConnection *> connections;
    QList<akashi::ClientSession *> clients;
    bool is_open = true;

    Rig()
    {
        settings.declare();
        world.createFloor("Floor");
        world.createArea("Second", 0);
        world.createArea("Third", 0);
        players.setCapacity(5);
        permissions.registerPermission({.id = akashi::permission::area_enter});
        permissions.registerGrantSource("test", "test", [this](const akashi::PermissionQuery &) { return is_open; }, "test", {akashi::permission::area_enter});
        const akashi::ClientSession::Parts l_parts{.identity = {.world = &world, .characters = &characters, .permissions = &permissions, .authenticators = &authenticators, .settings = &settings}};
        for (const int l_character : {0, 1, 0}) {
            connections.append(new akashi::FakeConnection(true));
            const int l_id = players.takeId();
            auto *l_client = new akashi::ClientSession(l_parts, connections.last(), l_id);
            l_client->identity().setAreaId(l_id == 2 ? 1 : 0);
            ClientIdentity &l_identity = l_client->identity();
            l_identity.setCharacter(characters.nameOf(l_character));
            l_identity.char_id = l_character;
            l_identity.spectator = false;
            area(l_client->identity().areaId()).enter(l_character, l_id);
            players.addClient(&l_client->person());
            clients.append(l_client);
        }
    }
    ~Rig() { qDeleteAll(clients); }

    Area &area(int f_id = 0) { return *world.areaById(f_id); }
    ClientIdentity &who(int f_client = 0) { return clients[f_client]->identity(); }
    Outcome move(int f_client, int f_area) { return movement.changeArea(who(f_client).actor(), {f_area}); }
    Outcome pick(int f_client, akashi::CharacterChange f_change) { return character.change(who(f_client).actor(), who(f_client).areaId(), f_change); }

    // Everything a player got since the last time, like "CT:Server|Hello|1".
    QStringList received(int f_client)
    {
        QStringList l_texts;
        for (const akashi::Packet &l_packet : std::as_const(connections[f_client]->written)) {
            l_texts.append(l_packet.header() + ":" + l_packet.fields().join('|'));
        }
        connections[f_client]->written.clear();
        return l_texts;
    }
    // The same without what AreaOverview sends.
    QStringList moves(int f_client)
    {
        QStringList l_texts = received(f_client);
        l_texts.removeIf([](const QString &f_text) { return !f_text.startsWith("CharsCheck") && !f_text.startsWith("CT") && !f_text.startsWith("DONE"); });
        return l_texts;
    }
    QString notice(const QString &f_text) const { return "CT:" + settings.nickname() + "|" + f_text + "|1"; }
};

class tst_Movement : public QObject
{
    Q_OBJECT

  private Q_SLOTS:
    void bothAreasAreTold();
    void aTakenCharacterIsLost();
    void areasHearWhoComesAndGoes();
    void joiningCanBeRefused();
    void whatKeepsSomebodyOut();
    void theRulesOfTheNewAreaCount();
    void aFailureBringsThemBack();
    void takingACharacter();
    void thePluginCanPickAnotherCharacter();
    void givingACharacterBack();
    void aCurseKeepsTheCharacter();
    void aFailureKeepsTheCharacter();
    void onlyPlayersMove();
    void whoIsGoneIsNotBroughtBack();
    void comingBackKeepsAreasAndCm();
};

void tst_Movement::bothAreasAreTold()
{
    Rig l_rig;
    l_rig.who(0).pairing_with = 1;
    QVERIFY(l_rig.move(0, 2).is_done);
    QCOMPARE(l_rig.who(0).areaId(), 2);
    QCOMPARE(l_rig.who(0).pairing_with, -1);
    QCOMPARE(l_rig.area(0).identities(), QVector<int>({1}));
    QCOMPARE(l_rig.area(2).identities(), QVector<int>({0}));
    QCOMPARE(l_rig.area(0).charactersTaken(), QList<int>({1}));
    QCOMPARE(l_rig.area(2).charactersTaken(), QList<int>({0}));

    // Everybody sees the list of the area they are in now.
    QCOMPARE(l_rig.moves(0), QStringList({"CharsCheck:-1|0|0", l_rig.notice("You moved to area Third")}));
    QCOMPARE(l_rig.moves(1), QStringList({"CharsCheck:0|-1|0"}));
    QVERIFY(l_rig.moves(2).isEmpty());

    QVERIFY(l_rig.move(1, 2).is_done);
    QCOMPARE(l_rig.moves(0), QStringList({"CharsCheck:-1|-1|0"}));
}

void tst_Movement::aTakenCharacterIsLost()
{
    Rig l_rig;
    QVariantMap l_told;
    QVERIFY(l_rig.actions.addDone("change_area", 0, [&](const ActionInfo &f_info) { l_told = f_info.values; }, "test"));
    QVERIFY(l_rig.move(0, 1).is_done);
    QVERIFY(l_rig.who(0).character().isEmpty());
    QCOMPARE(l_rig.who(0).char_id, -1);
    QCOMPARE(l_rig.area(1).charactersTaken(), QList<int>({0}));
    QVERIFY(!l_rig.area(0).charactersTaken().contains(0));
    QCOMPARE(l_rig.moves(0), QStringList({"CharsCheck:-1|0|0", "DONE:", l_rig.notice("You moved to area Second")}));
    // Nothing is new for the one who has the character.
    QVERIFY(l_rig.moves(2).isEmpty());

    QCOMPARE(l_told["area"].toInt(), 1);
    QCOMPARE(l_told["from_area"].toInt(), 0);
    QVERIFY(l_told["character_taken"].toBool());
}

void tst_Movement::areasHearWhoComesAndGoes()
{
    Rig l_rig;
    QStringList l_seen;
    for (const QString &l_event : {akashi::EnteredAreaEvent::id, akashi::LeftAreaEvent::id}) {
        l_rig.events.addObserver(l_event, 0, [&](const ActionInfo &f_info) {
            const int l_other = f_info.values.value("from_area", f_info.values.value("to_area")).toInt();
            l_seen << QString("%1 %2 %3 %4").arg(f_info.action, f_info.actor.character).arg(f_info.area_id).arg(l_other); }, "test");
    }
    // They know the new area before anybody reacts to them.
    QStringList l_before;
    l_rig.events.addObserver("left_area", 0, [&](const ActionInfo &) { l_before = l_rig.received(0); }, "test");
    QVERIFY(l_rig.move(0, 2).is_done);
    QCOMPARE(l_seen, QStringList({"left_area Phoenix 0 2", "entered_area Phoenix 2 0"}));
    QVERIFY(l_before.contains("HP:1|10"));
    // The list of areas is for another floor.
    QVERIFY(l_before.filter(QRegularExpression("^(FA|ARUP):")).isEmpty());
    QCOMPARE(l_rig.received(1).last(), QString("CharsCheck:0|-1|0"));

    l_seen.clear();
    l_rig.movement.leave(l_rig.who(0));
    QCOMPARE(l_seen, QStringList("left_area Phoenix 2 -1"));
    // Nobody moved, so nobody hears of it.
    l_seen.clear();
    l_rig.is_open = false;
    QVERIFY(!l_rig.move(1, 2).is_done);
    QVERIFY(l_seen.isEmpty());
}

void tst_Movement::joiningCanBeRefused()
{
    Rig l_rig;
    bool l_is_welcome = false;
    const auto l_join = [&] { return l_rig.movement.joinServer(l_rig.who(0), [&] { l_is_welcome = true; }); };
    l_rig.actions.addCheck("join_server", 0, [](const ActionInfo &f_info) -> Refusal { return "Not you, " + f_info.actor.ipid + "."; }, "test");
    l_rig.clients[0]->person().ipid = "abcd";
    QCOMPARE(l_join().text, QString("Not you, abcd."));
    QVERIFY(!l_is_welcome && !l_rig.clients[0]->person().isJoined());
    l_rig.actions.unregisterAll("test");
    QVERIFY(l_join().is_done);
    QVERIFY(l_is_welcome && l_rig.clients[0]->person().isJoined());
    // Nobody can be let in by name.
    QVERIFY(!l_rig.actions.perform(l_rig.who(1).actor(), 0, "join_server", {}).is_done);
}

void tst_Movement::whatKeepsSomebodyOut()
{
    Rig l_rig;
    QCOMPARE(l_rig.move(0, 0).text, QString("You are already in area Area 0").replace("Area 0", l_rig.world.areaName(0)));
    QCOMPARE(l_rig.move(0, 99).text, QString("That does not look like a valid area ID."));
    l_rig.is_open = false;
    QCOMPARE(l_rig.move(0, 1).text, QString("Area Second is locked."));
    QCOMPARE(l_rig.who(0).areaId(), 0);
    QVERIFY(l_rig.received(0).isEmpty() && l_rig.received(1).isEmpty());
}

void tst_Movement::theRulesOfTheNewAreaCount()
{
    Rig l_rig;
    ActionInfo l_asked;
    const akashi::ActionCheck l_check = [&](const ActionInfo &f_info) -> Refusal {
        l_asked = f_info;
        return f_info.area_id == 1 ? Refusal("Closed today.") : std::nullopt;
    };
    l_rig.world.floorById(0)->rules.append({.action = "change_area", .rule = "test", .settings = {}, .owner_id = "test", .function = l_check});
    QCOMPARE(l_rig.move(0, 1).text, QString("Closed today."));
    QCOMPARE(l_asked.actor.character_id, 0);
    QCOMPARE(l_asked.values["from_area"].toInt(), 0);
    QCOMPARE(l_rig.who(0).areaId(), 0);

    // A plugin may refuse it, but not send them elsewhere on the way.
    l_rig.actions.addChange("change_area", 0, [](const ActionInfo &, QVariantMap &f_values) { f_values["area"] = 1; }, "test");
    QVERIFY(!l_rig.move(0, 2).is_done);
    QCOMPARE(l_rig.who(0).areaId(), 0);
    l_rig.actions.unregisterAll("test");
    l_rig.actions.addCheck("change_area", 0, [](const ActionInfo &f_info) -> Refusal { return f_info.actor.character + " stays."; }, "test");
    QCOMPARE(l_rig.move(0, 2).text, QString("Phoenix stays."));
}

void tst_Movement::aFailureBringsThemBack()
{
    Rig l_rig;
    l_rig.who(0).pairing_with = 1;
    QTest::ignoreMessage(QtCriticalMsg, QRegularExpression("failed in change_area"));
    l_rig.actions.addView("change_area", 0, [](const ActionInfo &, int, QVariantMap &f_values) {
        f_values["nonsense"] = 1;
        return true; }, "test");
    QVERIFY(!l_rig.move(0, 1).is_done);
    QCOMPARE(l_rig.who(0).areaId(), 0);
    QCOMPARE(l_rig.who(0).character(), QString("Phoenix"));
    QCOMPARE(l_rig.who(0).char_id, 0);
    QCOMPARE(l_rig.who(0).pairing_with, 1);
    QVERIFY(l_rig.area(0).identities().contains(0) && l_rig.area(0).charactersTaken().contains(0));
    QCOMPARE(l_rig.area(1).identities(), QVector<int>({2}));
    QCOMPARE(l_rig.area(1).charactersTaken(), QList<int>({0}));
    QVERIFY(l_rig.received(0).isEmpty() && l_rig.received(1).isEmpty());
}

void tst_Movement::takingACharacter()
{
    Rig l_rig;
    QStringList l_names;
    l_rig.actions.addDone("change_character", 0, [&](const ActionInfo &f_info) { l_names << f_info.values["character"].toString() << f_info.actor.character << f_info.values["from_character_id"].toString(); }, "test");
    l_rig.who(0).pos = "jud";
    l_rig.who(0).spectator = true;
    QVERIFY(l_rig.pick(0, {2}).is_done);
    QCOMPARE(l_rig.who(0).character(), QString("Edgeworth"));
    QVERIFY(l_rig.who(0).pos.isEmpty());
    // Whoever has a character can speak, also with /switch.
    QVERIFY(!l_rig.who(0).spectator);
    QCOMPARE(l_names, QStringList({"Edgeworth", "Edgeworth", "0"}));
    QCOMPARE(l_rig.received(0), QStringList({"LE:", "CharsCheck:0|-1|-1", "PV:0|CID|2"}));
    QCOMPARE(l_rig.received(1), QStringList({"CharsCheck:0|-1|-1"}));
    QVERIFY(l_rig.received(2).isEmpty());

    // Somebody has it, and there is no such character.
    const Outcome l_taken = l_rig.pick(0, {1});
    QVERIFY(!l_taken.is_done && l_taken.text.isEmpty());
    QVERIFY(!l_rig.pick(0, {3}).is_done);
    QCOMPARE(l_rig.who(0).character(), QString("Edgeworth"));
    QVERIFY(l_rig.received(0).isEmpty());
}

void tst_Movement::thePluginCanPickAnotherCharacter()
{
    Rig l_rig;
    QString l_checked;
    l_rig.actions.addChange("change_character", 0, [](const ActionInfo &, QVariantMap &f_values) { f_values["character_id"] = 2; }, "test");
    l_rig.actions.addCheck("change_character", 0, [&](const ActionInfo &f_info) -> Refusal {
        l_checked = f_info.values["character"].toString();
        return std::nullopt; }, "test");
    QVERIFY(l_rig.actions.perform(l_rig.who(0).actor(), 0, "change_character", {{"character_id", 1}}).is_done);
    QCOMPARE(l_checked, QString("Edgeworth"));
    QCOMPARE(l_rig.who(0).character(), QString("Edgeworth"));
}

void tst_Movement::givingACharacterBack()
{
    Rig l_rig;
    QVERIFY(l_rig.pick(0, {-1, true}).is_done);
    QVERIFY(l_rig.who(0).character().isEmpty());
    QVERIFY(l_rig.who(0).spectator);
    QCOMPARE(l_rig.received(0), QStringList({"CharsCheck:0|-1|0", "DONE:"}));
    // The others may have it now.
    QCOMPARE(l_rig.received(1), QStringList({"CharsCheck:0|-1|0"}));

    // Without one there is nothing new for them.
    QVERIFY(l_rig.pick(0, {-1, true}).is_done);
    QCOMPARE(l_rig.received(0), QStringList({"DONE:"}));
    QVERIFY(l_rig.received(1).isEmpty());
    const akashi::ActionCheck l_check = [](const ActionInfo &) -> Refusal { return "No."; };
    l_rig.world.floorById(0)->rules.append({.action = "change_character", .rule = "test", .settings = {}, .owner_id = "test", .function = l_check});
    QCOMPARE(l_rig.pick(0, {2}).text, QString("No."));
    QCOMPARE(l_rig.pick(0, {-1}).text, QString("No."));
}

void tst_Movement::aCurseKeepsTheCharacter()
{
    Rig l_rig;
    l_rig.clients[0]->person().setSanction(akashi::sanction::charcurse, true);
    l_rig.clients[0]->person().charcurse_list.append(0);
    QVERIFY(!l_rig.pick(0, {2}).is_done);
    QVERIFY(!l_rig.pick(0, {-1}).is_done);
    QVERIFY(l_rig.received(0).isEmpty());
    QVERIFY(l_rig.pick(0, {-1, true}).is_done);
    QCOMPARE(l_rig.who(0).character(), QString("Phoenix"));
    QCOMPARE(l_rig.received(0), QStringList({"DONE:"}));
}

void tst_Movement::aFailureKeepsTheCharacter()
{
    Rig l_rig;
    QTest::ignoreMessage(QtCriticalMsg, QRegularExpression("failed in change_character"));
    l_rig.actions.addView("change_character", 0, [](const ActionInfo &, int, QVariantMap &f_values) {
        f_values["nonsense"] = 1;
        return true; }, "test");
    l_rig.who(0).pos = "jud";
    QVERIFY(!l_rig.pick(0, {2}).is_done);
    QCOMPARE(l_rig.who(0).character(), QString("Phoenix"));
    QCOMPARE(l_rig.who(0).char_id, 0);
    QCOMPARE(l_rig.who(0).pos, QString("jud"));
    QVERIFY(!l_rig.area().charactersTaken().contains(2));
    QVERIFY(l_rig.area().charactersTaken().contains(0));
}

void tst_Movement::onlyPlayersMove()
{
    Rig l_rig;
    QVERIFY(!l_rig.actions.perform(akashi::Actor::server("plugin"), 0, "change_area", {{"area", 1}}).is_done);
    QVERIFY(!l_rig.actions.perform(akashi::Actor::server("plugin"), 0, "change_character", {{"character_id", 2}}).is_done);
    QVERIFY(l_rig.actions.perform(l_rig.who(0).actor(), 0, "change_area", {{"area", 2}}).is_done);
    QCOMPARE(l_rig.who(0).areaId(), 2);
}

void tst_Movement::whoIsGoneIsNotBroughtBack()
{
    Rig l_rig;
    // While the others are told, somebody throws the player out. Then the
    // plugin fails.
    QTest::ignoreMessage(QtCriticalMsg, QRegularExpression("failed in change_area"));
    l_rig.actions.addView("change_area", 0, [&](const ActionInfo &, int, QVariantMap &f_values) {
        if (l_rig.players.identityById(0)) {
            l_rig.players.removeClient(0);
            l_rig.movement.leave(l_rig.who(0));
        }
        f_values["nonsense"] = 1;
        return true; }, "test");
    QVERIFY(!l_rig.move(0, 2).is_done);
    for (int i = 0; i < 3; ++i) {
        QVERIFY(!l_rig.area(i).identities().contains(0));
    }
    QVERIFY(l_rig.area(2).charactersTaken().isEmpty());
    QCOMPARE(l_rig.area(0).charactersTaken(), QList<int>({1}));
}

void tst_Movement::comingBackKeepsAreasAndCm()
{
    Rig l_rig;
    // Cleo is CM of the area she is in and of another one, and invited to a third.
    l_rig.area(1).addOwner(2);
    l_rig.area(2).addOwner(2);
    l_rig.area(1).setLockState(Area::LockState::Locked);
    l_rig.area(0).invite(2);

    l_rig.movement.takeOver(l_rig.who(2), l_rig.who(1));
    l_rig.movement.leave(l_rig.who(2));
    QCOMPARE(l_rig.who(1).areaId(), 1);
    QCOMPARE(l_rig.area(1).owners(), QList<int>({1}));
    QCOMPARE(l_rig.area(2).owners(), QList<int>({1}));
    QCOMPARE(l_rig.area(0).invited(), QList<int>({1}));
    QCOMPARE(l_rig.area(0).owners(), QList<int>());
    // There was a CM all the time.
    QCOMPARE(l_rig.area(1).lockState(), Area::LockState::Locked);

    l_rig.movement.giveUpAreas(l_rig.who(1));
    QVERIFY(l_rig.area(1).owners().isEmpty());
    QCOMPARE(l_rig.area(1).lockState(), Area::LockState::Free);
}

}
}

QTEST_GUILESS_MAIN(tests::unittests::tst_Movement)

#include "tst_movement.moc"
