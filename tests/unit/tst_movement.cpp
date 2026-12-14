// AI-generated: written by Claude.
#include "akashi/area_rule.h"
#include "akashi/permissions.h"
#include "core/actions/character_actions.h"
#include "core/actions/movement_actions.h"
#include "core/area_rules.h"
#include "core/authenticator_registry.h"
#include "core/broadcaster.h"
#include "core/character_list.h"
#include "core/client_identity.h"
#include "core/client_session.h"
#include "core/permission_registry.h"
#include "core/player_directory.h"
#include "core/server_settings.h"
#include "log/log.h"
#include "plugins/service_registry.h"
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
    akashi::ServiceRegistry services;
    akashi::RuleRegistry rules;
    QSettings areas_ini{QStringLiteral("tst_movement_blank_areas.ini"), QSettings::IniFormat};
    akashi::World world{&rules, &services, &areas_ini};
    akashi::PlayerDirectory players;
    akashi::CharacterList characters{{"Phoenix", "Maya", "Edgeworth"}};
    akashi::Broadcaster broadcaster{world, players, characters};
    akashi::PermissionRegistry permissions;
    akashi::AuthenticatorRegistry authenticators;
    akashi::Log log;
    akashi::AreaRules area_rules{world, rules, &services};
    akashi::Actions actions{world, players, area_rules, log};
    akashi::MovementActions movement{actions, players, world, characters, area_rules, broadcaster, settings};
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
        const akashi::ServerParts l_parts{.world = &world, .players = &players, .broadcaster = &broadcaster, .characters = &characters, .settings = &settings, .movement_actions = &movement, .character_actions = &character, .rules = &rules, .area_rules = &area_rules, .permissions = &permissions, .authenticators = &authenticators, .services = &services};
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
    QString notice(const QString &f_text) const { return "CT:" + settings.nickname() + "|" + f_text + "|1"; }
};

class tst_Movement : public QObject
{
    Q_OBJECT

  private Q_SLOTS:
    void bothAreasAreTold();
    void aTakenCharacterIsLost();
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
    QCOMPARE(l_rig.received(0), QStringList({"CharsCheck:-1|0|0", l_rig.notice("You moved to area Third")}));
    QCOMPARE(l_rig.received(1), QStringList({"CharsCheck:0|-1|0"}));
    QVERIFY(l_rig.received(2).isEmpty());

    QVERIFY(l_rig.move(1, 2).is_done);
    QCOMPARE(l_rig.received(0), QStringList({"CharsCheck:-1|-1|0"}));
}

void tst_Movement::aTakenCharacterIsLost()
{
    Rig l_rig;
    QVariantMap l_event;
    QVariantMap l_told;
    l_rig.rules.registerObserver(akashi::AreaEvents::PlayerJoined, 0, [&](const akashi::RuleContext &f_context) { l_event = f_context.payload; });
    QVERIFY(l_rig.actions.addDone("change_area", 0, [&](const ActionInfo &f_info) { l_told = f_info.values; }, "test"));
    QVERIFY(l_rig.move(0, 1).is_done);
    QVERIFY(l_rig.who(0).character().isEmpty());
    QCOMPARE(l_rig.who(0).char_id, -1);
    QCOMPARE(l_rig.area(1).charactersTaken(), QList<int>({0}));
    QVERIFY(!l_rig.area(0).charactersTaken().contains(0));
    QCOMPARE(l_rig.received(0), QStringList({"CharsCheck:-1|0|0", "DONE:", l_rig.notice("You moved to area Second")}));
    // Nothing is new for the one who has the character.
    QVERIFY(l_rig.received(2).isEmpty());

    QCOMPARE(l_event["from_area"].toInt(), 0);
    QCOMPARE(l_event["from_floor"].toInt(), 0);
    QCOMPARE(l_event["area_name"].toString(), QString("Second"));
    QVERIFY(l_event["character_taken"].toBool());
    QVERIFY(l_event["char_name"].toString().isEmpty());
    QCOMPARE(l_told["area"].toInt(), 1);
    QVERIFY(l_told["character_taken"].toBool());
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
    QVariantMap l_asked;
    l_rig.world.floorById(0)->before_rules.append({akashi::AreaEvents::PlayerJoined, "test", [&](const akashi::RuleContext &f_context) -> akashi::RuleVerdict {
                                                       l_asked = f_context.payload;
                                                       return {f_context.area_id != 1, "Closed today."};
                                                   },
                                                   "test",
                                                   {}});
    QCOMPARE(l_rig.move(0, 1).text, QString("Closed today."));
    QCOMPARE(l_asked["character_id"].toInt(), 0);
    QCOMPARE(l_asked["area_name"].toString(), QString("Second"));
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
    l_rig.rules.registerObserver(akashi::AreaEvents::CharacterChanged, 0, [&](const akashi::RuleContext &f_context) {
        for (const QString &l_key : {"character", "char_name", "from_character_id"}) {
            l_names.append(f_context.payload.value(l_key).toString());
        } });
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
    // Giving it back asks no rules, so it must not become taking one.
    QVERIFY(!l_rig.pick(0, {-1}).is_done);
    QCOMPARE(l_rig.who(0).character(), QString("Edgeworth"));
}

void tst_Movement::givingACharacterBack()
{
    Rig l_rig;
    l_rig.world.floorById(0)->before_rules.append({akashi::AreaEvents::CharacterChanged, "test", [](const akashi::RuleContext &) -> akashi::RuleVerdict { return {false, "No."}; }, "test", {}});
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
    QCOMPARE(l_rig.pick(0, {2}).text, QString("No."));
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
