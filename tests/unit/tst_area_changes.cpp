// AI-generated: written by Claude.
#include "akashi/permissions.h"
#include "core/actions/area_actions.h"
#include "core/actions/evidence_actions.h"
#include "core/actions/judge_actions.h"
#include "core/actions/movement_actions.h"
#include "core/actions/music_actions.h"
#include "core/actions/notecard_actions.h"
#include "core/actions/testimony_actions.h"
#include "core/actions/timer_actions.h"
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
#include "protocol/ao2/evidence.h"
#include "settings/config_store.h"
#include "testtools/fake_connection.h"
#include "world/area.h"
#include "world/floor.h"
#include "world/jukebox.h"
#include "world/rule_registry.h"
#include "world/world.h"

#include <QRegularExpression>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>

using akashi::ActionInfo;
using akashi::Area;
using akashi::Outcome;
using akashi::Refusal;
using Access = akashi::EvidenceStore::Access;

namespace tests {
namespace unittests {

// Anna and Bob in the first area, Cleo in the second.
struct Rig
{
    QTemporaryDir dir;
    akashi::ConfigStore config{dir.path()};
    ServerSettings settings{&config};
    akashi::RuleRegistry rules;
    QSettings areas_ini{QStringLiteral("tst_area_changes_blank_areas.ini"), QSettings::IniFormat};
    akashi::World world{&rules, &areas_ini};
    akashi::PlayerDirectory players;
    akashi::CharacterList characters{{}};
    akashi::Broadcaster broadcaster{world, players, characters};
    akashi::PermissionRegistry permissions;
    akashi::AuthenticatorRegistry authenticators;
    akashi::Log log;
    akashi::Actions actions{world, players, log};
    akashi::Events server_events{world};
    akashi::ArupBroadcaster area_updates;
    akashi::AreaOverview overview{world, players, area_updates, settings};
    akashi::EvidenceActions evidence{actions, players};
    akashi::AreaActions controls{actions, players, settings};
    akashi::JudgeActions judge{actions, players};
    akashi::MusicActions music{actions, world};
    akashi::NotecardActions notecards{actions, settings};
    akashi::TestimonyActions testimony{actions, settings};
    akashi::TimerActions timers{actions, world};
    akashi::MovementActions movement{actions, players, world, characters, server_events, overview, broadcaster, settings};
    QList<akashi::FakeConnection *> connections;
    QList<akashi::ClientSession *> clients;

    Rig()
    {
        settings.declare();
        world.createFloor("Floor");
        world.createArea("Second", 0);
        players.setCapacity(5);
        for (const QString &l_permission : {akashi::permission::area_cm, akashi::permission::area_enter, akashi::permission::use_wtce, akashi::permission::change_music}) {
            permissions.registerPermission({.id = l_permission});
        }
        const auto l_grants = [this](const akashi::PermissionQuery &f_query) {
            return f_query.permission == akashi::permission::area_cm ? area().owners().contains(f_query.client_identity_id) : !blocked.contains(f_query.client_identity_id);
        };
        permissions.registerGrantSource("test", "test", l_grants, "test", {akashi::permission::area_cm, akashi::permission::use_wtce, akashi::permission::change_music});
        const akashi::ClientSession::Parts l_parts{.identity = {.world = &world, .characters = &characters, .permissions = &permissions, .authenticators = &authenticators, .settings = &settings}};
        for (const QString &l_name : {"Anna", "Bob", "Cleo"}) {
            connections.append(new akashi::FakeConnection(true));
            const int l_id = players.takeId();
            auto *l_client = new akashi::ClientSession(l_parts, connections.last(), l_id);
            l_client->identity().setOocName(l_name);
            l_client->identity().setAreaId(l_id == 2 ? 1 : 0);
            l_client->identity().setCharacter(l_name + "'s character");
            l_client->identity().spectator = false;
            world.areaById(l_client->identity().areaId())->enter(-1, l_id);
            players.addClient(&l_client->person());
            clients.append(l_client);
        }
    }
    ~Rig() { qDeleteAll(clients); }

    // A second character for somebody, with the next number.
    akashi::ClientIdentity &addIdentity(int f_client, int f_area)
    {
        akashi::ClientIdentity *l_identity = &clients[f_client]->identity().addAnother(players.takeId());
        l_identity->setOocName("Second");
        l_identity->setAreaId(f_area);
        l_identity->spectator = false;
        players.addIdentity(l_identity);
        world.areaById(f_area)->enter(-1, l_identity->id());
        return *l_identity;
    }

    QList<int> blocked;

    akashi::Actor actor(int f_client = 0) const
    {
        const akashi::ClientSession *l_client = clients[f_client];
        return {.client_session_id = f_client, .client_identity_id = f_client, .character = l_client->identity().character(), .ooc_name = l_client->identity().oocName(), .ipid = "ip"};
    }
    Area &area() { return *world.areaById(0); }
    void addRule(const QString &f_action, const QString &f_reason)
    {
        const akashi::ActionCheck l_check = [f_reason](const akashi::ActionInfo &) -> akashi::Refusal { return f_reason; };
        world.floorById(0)->rules.append({.action = f_action, .rule = "test", .settings = {}, .owner_id = "test", .function = l_check});
    }
    // What was told once an action was done, with the values as text.
    void watch(const QString &f_action, const QStringList &f_keys)
    {
        actions.addDone(f_action, 0, [this, f_keys](const ActionInfo &f_info) {
            for (const QString &l_key : f_keys) {
                events.append(f_info.values.value(l_key).toString());
            } }, "test");
    }
    QStringList events;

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
    // The names in the last evidence list that a player got.
    QStringList evidenceOf(int f_client)
    {
        QStringList l_names{"no list"};
        for (const akashi::Packet &l_packet : std::as_const(connections[f_client]->written)) {
            if (const auto l_list = ao2::EvidenceListToClient::read(l_packet); l_packet.header() == "LE" && l_list) {
                l_names.clear();
                for (const akashi::Evidence &l_item : l_list->evidence) {
                    l_names.append(l_item.name);
                }
            }
        }
        connections[f_client]->written.clear();
        return l_names;
    }
};

class tst_AreaChanges : public QObject
{
    Q_OBJECT

  private Q_SLOTS:
    void evidenceComesAndGoes();
    void everybodyCountsTheirOwnList();
    void evidenceThatIsNotThere();
    void rulesGuardTheEvidence();
    void aNewCmSeesWhatIsHidden();
    void ownersComeBackWhenItFails();
    void whoLeftDoesNotComeBackAsOwner();
    void ownersAreCheckedAgain();
    void closingInvitesEverybodyInside();
    void statusAndDocument();
    void theJudgeNeedsPermission();
    void splashesNeedABreak();
    void penaltiesHaveTwoBars();
    void lookersOnPlayNoMusic();
    void pluginsCanDoAllOfIt();
    void everyIdentityStandsForItself();
    void leavingTakesAllIdentitiesAlong();
    void eventsSayWhoItWas();
    void onlyTheInvitedPlayerIsTold();
    void settingsAreSwitches();
    void theJukeboxStopsOnlyWhenItWorked();
    void timersRunDownOnce();
    void theTimerOfTheServerReachesEverybody();
    void notecardsStaySecret();
    void aTestimonyFromStartToEnd();
    void everyIdentityOfSomebodyIsAway();
};

void tst_AreaChanges::everyIdentityStandsForItself()
{
    Rig l_rig;
    akashi::ClientIdentity &l_second = l_rig.addIdentity(0, 0);
    const akashi::Actor l_actor{.client_session_id = 0, .client_identity_id = l_second.id(), .character = "Other"};
    l_rig.area().setEvidenceAccess(Access::HiddenCm);
    l_rig.area().appendEvidence({"Secret", "<owner=pro>", ""});
    l_rig.area().appendEvidence({"Knife", "<owner=all>", ""});

    // Only one of the two is CM, and sees what is hidden.
    QVERIFY(l_rig.controls.changeOwner(l_actor, 0, {l_second.id(), true}).is_done);
    QCOMPARE(l_rig.area().owners(), QList<int>({3}));
    QVERIFY(l_second.canPerform(akashi::permission::area_cm));
    QVERIFY(!l_rig.clients[0]->identity().canPerform(akashi::permission::area_cm));
    QVERIFY(l_rig.evidence.edit(l_actor, 0, {1, "Letter", "<owner=pro>", ""}).is_done);
    QCOMPARE(l_rig.area().evidence().at(0).name, QString("Letter"));
    QVERIFY(l_rig.evidence.edit(l_rig.actor(), 0, {1, "Spoon", "<owner=all>", ""}).is_done);
    QCOMPARE(l_rig.area().evidence().at(1).name, QString("Spoon"));

    // Each has its own break between two large texts, and its own place.
    QVERIFY(l_rig.judge.showSplash(l_actor, 0, {"testimony1"}).is_done);
    QVERIFY(!l_rig.judge.showSplash(l_actor, 0, {"testimony1"}).is_done);
    QVERIFY(l_rig.judge.showSplash(l_rig.actor(), 0, {"testimony1"}).is_done);
    QVERIFY(l_rig.area().judgelog().first().contains("[3] Other"));
    l_second.pos = "jud";
    QVERIFY(l_rig.clients[0]->identity().pos.isEmpty());
}

void tst_AreaChanges::leavingTakesAllIdentitiesAlong()
{
    Rig l_rig;
    const akashi::ClientIdentity &l_second = l_rig.addIdentity(0, 1);
    Area &l_other = *l_rig.world.areaById(1);
    l_other.addOwner(l_second.id());
    l_rig.area().addOwner(0);
    l_rig.clients[0]->person().advanceStage(akashi::ClientPerson::Stage::Joined);
    for (akashi::ClientIdentity *l_identity : l_rig.clients[0]->person().identities) {
        l_rig.movement.leave(*l_identity);
    }
    QCOMPARE(l_rig.area().identities(), QVector<int>({1}));
    QCOMPARE(l_other.identities(), QVector<int>({2}));
    QVERIFY(l_other.owners().isEmpty() && l_other.invited().isEmpty() && l_rig.area().owners().isEmpty());
}

void tst_AreaChanges::eventsSayWhoItWas()
{
    Rig l_rig;
    const akashi::ClientIdentity &l_second = l_rig.addIdentity(0, 1);
    QList<akashi::Actor> l_seen;
    const auto l_watch = [&](const ActionInfo &f_info) { l_seen.append(f_info.actor); };
    l_rig.actions.addDone("change_status", 0, l_watch, "test");
    l_rig.server_events.addObserver("rolled", 0, l_watch, "test");
    QVERIFY(l_rig.controls.changeStatus(l_second.actor(), 1, {"rp"}).is_done);
    l_rig.server_events.tell("rolled", l_second.actor(), l_second.area(), {});
    QCOMPARE(l_seen.size(), 2);
    for (const akashi::Actor &l_actor : std::as_const(l_seen)) {
        QCOMPARE(l_actor.client_session_id, 0);
        QCOMPARE(l_actor.client_identity_id, 3);
        QCOMPARE(l_actor.ooc_name, QString("Second"));
    }
}

void tst_AreaChanges::evidenceComesAndGoes()
{
    Rig l_rig;
    l_rig.watch("add_evidence", {"name"});
    QVERIFY(l_rig.evidence.add(l_rig.actor(), 0, {"Knife", "sharp", "k.png"}).is_done);
    QVERIFY(l_rig.evidence.add(l_rig.actor(1), 0, {"Gun", "loud", "g.png"}).is_done);
    QCOMPARE(l_rig.events, QStringList({"Knife", "Gun"}));
    QCOMPARE(l_rig.evidenceOf(1), QStringList({"Knife", "Gun"}));
    QVERIFY(l_rig.received(2).isEmpty());
    QVERIFY(l_rig.evidence.edit(l_rig.actor(), 0, {2, "Pistol", "", ""}).is_done);
    QCOMPARE(l_rig.evidence.swap(l_rig.actor(), 0, {{0, 1}}).text, QString("The evidence 0 and 1 have been swapped."));
    QCOMPARE(l_rig.evidenceOf(1), QStringList({"Pistol", "Knife"}));
    QVERIFY(l_rig.evidence.remove(l_rig.actor(), 0, {1}).is_done);
    QCOMPARE(l_rig.evidenceOf(0), QStringList({"Knife"}));
}

void tst_AreaChanges::everybodyCountsTheirOwnList()
{
    Rig l_rig;
    l_rig.area().setEvidenceAccess(Access::HiddenCm);
    l_rig.area().appendEvidence({"Secret", "<owner=pro>", ""});
    l_rig.area().appendEvidence({"Knife", "<owner=all>", ""});
    l_rig.clients[0]->identity().pos = "def";
    QVERIFY(l_rig.evidence.edit(l_rig.actor(), 0, {1, "Spoon", "blunt", ""}).is_done);
    QCOMPARE(l_rig.area().evidence().at(1).name, QString("Spoon"));
    QCOMPARE(l_rig.area().evidence().at(1).description, QString("<owner=all>\nblunt"));
    QVERIFY(!l_rig.evidence.remove(l_rig.actor(), 0, {2}).is_done);
    // The server sees everything.
    QVERIFY(l_rig.evidence.remove(akashi::Actor::server("Test"), 0, {1}).is_done);
    QCOMPARE(l_rig.area().evidence().value(0).name, QString("Spoon"));
}

void tst_AreaChanges::evidenceThatIsNotThere()
{
    Rig l_rig;
    QCOMPARE(l_rig.evidence.swap(l_rig.actor(), 0, {{0, 0}}).text, QString("No evidence in area."));
    l_rig.area().appendEvidence({"Knife", "", ""});
    for (const int l_number : {-1, 0, 2}) {
        QCOMPARE(l_rig.evidence.edit(l_rig.actor(), 0, {l_number, "x", "", ""}).text, QString("There is no such evidence."));
        QCOMPARE(l_rig.evidence.remove(l_rig.actor(), 0, {l_number}).text, QString("There is no such evidence."));
    }
    for (const QVariantList &l_places : {QVariantList{0, 1}, QVariantList{-1, 0}, QVariantList{0}, QVariantList{"x", 0}}) {
        QCOMPARE(l_rig.evidence.swap(l_rig.actor(), 0, {l_places}).text, QString("Unable to swap evidence. Evidence ID out of range."));
    }
    QVERIFY(!l_rig.evidence.changeAccess(l_rig.actor(), 0, {"nobody"}).is_done);
    QCOMPARE(l_rig.area().evidence().size(), 1);
    QVERIFY(l_rig.received(1).isEmpty());
}

void tst_AreaChanges::rulesGuardTheEvidence()
{
    Rig l_rig;
    l_rig.watch("change_evidence_access", {"access"});
    QCOMPARE(l_rig.evidence.changeAccess(l_rig.actor(), 0, {"mod"}).text, QString("Changed evidence mod."));
    QCOMPARE(l_rig.area().evidenceAccess(), Access::Mod);
    l_rig.addRule("change_evidence_access", "Hands off.");
    QCOMPARE(l_rig.evidence.changeAccess(l_rig.actor(), 0, {"ffa"}).text, QString("Hands off."));
    QCOMPARE(l_rig.events, QStringList({"mod"}));
    QVERIFY(l_rig.evidence.add(l_rig.actor(), 0, {"Knife", "", ""}).is_done);
}

void tst_AreaChanges::aNewCmSeesWhatIsHidden()
{
    Rig l_rig;
    l_rig.area().setEvidenceAccess(Access::HiddenCm);
    l_rig.area().appendEvidence({"Secret", "<owner=pro>", ""});
    QVERIFY(l_rig.controls.changeOwner(l_rig.actor(), 0, {0, true}).is_done);
    QCOMPARE(l_rig.received(1), QStringList({l_rig.notice("Anna is now CM in this area.")}));
    QCOMPARE(l_rig.evidenceOf(0), QStringList({"Secret"}));
    QVERIFY(l_rig.controls.changeOwner(l_rig.actor(), 0, {0, false}).is_done);
    QCOMPARE(l_rig.evidenceOf(0), QStringList());
}

void tst_AreaChanges::ownersComeBackWhenItFails()
{
    Rig l_rig;
    l_rig.controls.changeOwner(l_rig.actor(), 0, {0, true});
    l_rig.controls.changeLock(l_rig.actor(), 0, {Area::LockState::Locked});
    l_rig.actions.addView("change_owner", 0, [](const ActionInfo &, int, QVariantMap &f_values) { f_values["owner"] = "nobody"; return true; }, "test");
    QTest::ignoreMessage(QtCriticalMsg, QRegularExpression("The plugin test failed in change_owner"));
    QVERIFY(!l_rig.controls.changeOwner(l_rig.actor(), 0, {0, false}).is_done);
    QCOMPARE(l_rig.area().owners(), QList<int>({0}));
    QVERIFY(l_rig.area().invited().contains(0));
    QCOMPARE(l_rig.area().lockState(), Area::LockState::Locked);
}

void tst_AreaChanges::whoLeftDoesNotComeBackAsOwner()
{
    Rig l_rig;
    l_rig.area().addOwner(1);
    // Bob leaves the server while a plugin looks at the status.
    l_rig.actions.addView("change_status", 0, [&](const ActionInfo &, int, QVariantMap &f_values) {
        l_rig.area().removeOwner(1);
        l_rig.players.removeClient(1);
        f_values["nonsense"] = 1;
        return true; }, "test");
    QTest::ignoreMessage(QtCriticalMsg, QRegularExpression("The plugin test failed in change_status"));
    QVERIFY(!l_rig.controls.changeStatus(l_rig.actor(), 0, {"rp"}).is_done);
    QVERIFY(l_rig.area().owners().isEmpty());
    QVERIFY(l_rig.area().invited().isEmpty());
}

void tst_AreaChanges::ownersAreCheckedAgain()
{
    Rig l_rig;
    l_rig.watch("change_owner", {"owner", "added"});
    QCOMPARE(l_rig.controls.changeOwner(l_rig.actor(), 0, {9, true}).text, QString("Unable to find client with ID 9."));
    QCOMPARE(l_rig.controls.changeOwner(l_rig.actor(), 0, {1, false}).text, QString("That user is not CMed."));
    QVERIFY(l_rig.controls.changeOwner(l_rig.actor(), 0, {1, true}).is_done);
    QCOMPARE(l_rig.controls.changeOwner(l_rig.actor(), 0, {1, true}).text, QString("User is already a CM in this area."));
    QCOMPARE(l_rig.events, QStringList({"1", "true"}));
}

void tst_AreaChanges::closingInvitesEverybodyInside()
{
    Rig l_rig;
    l_rig.watch("change_lock", {"state"});
    QCOMPARE(l_rig.controls.changeLock(l_rig.actor(), 0, {Area::LockState::Free}).text, QString("This area is not locked."));
    QVERIFY(l_rig.controls.changeLock(l_rig.actor(), 0, {Area::LockState::Locked}).is_done);
    QCOMPARE(l_rig.area().invited(), QList<int>({0, 1}));
    QCOMPARE(l_rig.received(1), QStringList({l_rig.notice("This area is now locked.")}));
    QCOMPARE(l_rig.controls.changeLock(l_rig.actor(), 0, {Area::LockState::Locked}).text, QString("This area is already locked."));
    QVERIFY(l_rig.controls.changeLock(l_rig.actor(), 0, {Area::LockState::Spectatable}).is_done);
    QCOMPARE(l_rig.events, QStringList({"locked", "spectatable"}));
}

void tst_AreaChanges::statusAndDocument()
{
    Rig l_rig;
    l_rig.watch("change_status", {"status"});
    l_rig.watch("change_document", {"document"});
    QVERIFY(l_rig.controls.changeStatus(l_rig.actor(), 0, {"LFP"}).is_done);
    QCOMPARE(l_rig.area().status(), QString("LOOKING-FOR-PLAYERS"));
    QVERIFY(l_rig.controls.changeStatus(l_rig.actor(), 0, {"asleep"}).text.startsWith("That does not look like a valid status."));
    QVERIFY(l_rig.controls.changeDocument(l_rig.actor(), 0, {"link"}).is_done);
    QCOMPARE(l_rig.area().document(), QString("link"));
    QVERIFY(l_rig.controls.changeDocument(l_rig.actor(), 0, {}).is_done);
    QCOMPARE(l_rig.area().document(), QString("No document."));
    QCOMPARE(l_rig.events, QStringList({"lfp", "link", ""}));
    QCOMPARE(l_rig.received(1), QStringList({l_rig.notice("Anna's character changed status to LFP"), l_rig.notice("Anna changed the document."), l_rig.notice("Anna cleared the document.")}));
}

void tst_AreaChanges::theJudgeNeedsPermission()
{
    Rig l_rig;
    const auto l_texts = [&] { return QStringList({l_rig.judge.showSplash(l_rig.actor(), 0, {"testimony1"}).text, l_rig.judge.changePenalty(l_rig.actor(), 0, {1, 5}).text}); };
    const QString l_looking = "Spectators are blocked from using the judge controls.";
    l_rig.clients[0]->identity().spectator = true;
    QCOMPARE(l_texts(), QStringList({l_looking, l_looking}));
    l_rig.clients[0]->identity().spectator = false;
    l_rig.area().spectatable();
    QCOMPARE(l_texts(), QStringList({l_looking, l_looking}));
    l_rig.area().invite(0);
    l_rig.blocked = {0};
    const QString l_blocked = "You are blocked from using the judge controls.";
    QCOMPARE(l_texts(), QStringList({l_blocked, l_blocked}));
    QVERIFY(l_rig.received(1).isEmpty());
    QVERIFY(l_rig.area().judgelog().isEmpty());
}

void tst_AreaChanges::splashesNeedABreak()
{
    Rig l_rig;
    l_rig.watch("show_splash", {"splash"});
    l_rig.addRule("show_splash", "Not now.");
    QCOMPARE(l_rig.judge.showSplash(l_rig.actor(), 0, {"testimony1"}).text, QString("Not now."));
    l_rig.world.floorById(0)->rules.clear();
    // What was refused does not count.
    QVERIFY(l_rig.judge.showSplash(l_rig.actor(), 0, {"judgeruling", "1"}).is_done);
    const Outcome l_second = l_rig.judge.showSplash(l_rig.actor(), 0, {"testimony1"});
    QVERIFY(!l_second.is_done);
    QVERIFY(l_second.text.isEmpty());
    QVERIFY(l_rig.judge.showSplash(l_rig.actor(1), 0, {"testimony1"}).is_done);
    QCOMPARE(l_rig.received(1), QStringList({"RT:judgeruling|1", "RT:testimony1"}));
    QCOMPARE(l_rig.events, QStringList({"judgeruling", "testimony1"}));
    QCOMPARE(l_rig.area().judgelog().size(), 2);
    QVERIFY(l_rig.area().judgelog().at(0).endsWith(": [0] Anna's character (ip) WT/CE"));
}

void tst_AreaChanges::penaltiesHaveTwoBars()
{
    Rig l_rig;
    QVERIFY(l_rig.judge.changePenalty(l_rig.actor(), 0, {1, 4}).is_done);
    QVERIFY(l_rig.judge.changePenalty(l_rig.actor(), 0, {2, 99}).is_done);
    QCOMPARE(l_rig.received(1), QStringList({"HP:1|4", "HP:2|10", "HP:1|4", "HP:2|10"}));
    QVERIFY(!l_rig.judge.changePenalty(l_rig.actor(), 0, {3, 4}).is_done);
    QCOMPARE(l_rig.area().defHP(), 4);
}

void tst_AreaChanges::lookersOnPlayNoMusic()
{
    Rig l_rig;
    l_rig.area().spectatable();
    using akashi::music::Source;
    for (const Source l_source : {Source::List, Source::Play}) {
        QCOMPARE(l_rig.music.play(l_rig.actor(), 0, {"song.mp3", l_source}).text, QString("Spectators are blocked from changing the music."));
    }
    QCOMPARE(l_rig.music.playAmbience(l_rig.actor(), 0, {"song.mp3", Source::Play}).text, QString("Spectators are blocked from changing the ambience."));
    QCOMPARE(l_rig.music.request(l_rig.actor(), 0, {"song.mp3", Source::Play}).text, QString("Spectators are blocked from changing the music."));
    l_rig.area().invite(0);
    QVERIFY(l_rig.music.play(l_rig.actor(), 0, {"song.mp3", Source::Play}).is_done);
}

void tst_AreaChanges::pluginsCanDoAllOfIt()
{
    Rig l_rig;
    const akashi::Actor l_server = akashi::Actor::server("Clerk");
    const QList<std::pair<QString, QVariantMap>> l_all = {
        {"add_evidence", {{"name", "Knife"}}},
        {"add_evidence", {{"name", "Gun"}}},
        {"edit_evidence", {{"number", 1}, {"name", "Spoon"}}},
        {"swap_evidence", {{"indexes", QVariantList{0, 1}}}},
        {"remove_evidence", {{"number", 1}}},
        {"change_evidence_access", {{"access", "cm"}}},
        {"change_lock", {{"state", "spectatable"}}},
        {"change_owner", {{"owner", 1}, {"added", true}}},
        {"change_status", {{"status", "recess"}}},
        {"change_document", {{"document", "link"}}},
        {"show_splash", {{"splash", "testimony1"}}},
        {"change_penalty", {{"bar", 2}, {"value", 3}}},
    };
    for (const auto &[l_name, l_values] : l_all) {
        const Outcome l_outcome = l_rig.actions.perform(l_server, 0, l_name, l_values);
        QVERIFY2(l_outcome.is_done, qPrintable(l_name + ": " + l_outcome.text));
    }
    QCOMPARE(l_rig.area().evidence().size(), 1);
    QCOMPARE(l_rig.area().evidence().at(0).name, QString("Spoon"));
    QCOMPARE(l_rig.area().lockState(), Area::LockState::Spectatable);
    QCOMPARE(l_rig.area().owners(), QList<int>({1}));
    QVERIFY(l_rig.area().judgelog().at(1).endsWith(": Clerk updated the penalties"));
    QVERIFY(l_rig.received(0).contains(l_rig.notice("Clerk changed status to RECESS")));
    QVERIFY(!l_rig.actions.perform(l_server, 0, "change_lock", {{"state", "ajar"}}).is_done);
}

void tst_AreaChanges::onlyTheInvitedPlayerIsTold()
{
    Rig l_rig;
    QVERIFY(l_rig.controls.changeInvitation(l_rig.actor(), 0, {2, true}).is_done);
    QVERIFY(l_rig.area().invited().contains(2));
    QVERIFY(l_rig.received(0).isEmpty());
    // Cleo stands in the other area.
    QCOMPARE(l_rig.received(2), QStringList{l_rig.notice("You were invited and given access to " + l_rig.area().name())});
    QCOMPARE(l_rig.controls.changeInvitation(l_rig.actor(), 0, {2, true}).text, QString("That ID is already on the invite list."));
    QVERIFY(l_rig.controls.changeInvitation(l_rig.actor(), 0, {2, false}).is_done);
    QVERIFY(l_rig.area().invited().isEmpty());
    QVERIFY(!l_rig.controls.changeInvitation(l_rig.actor(), 0, {9, true}).is_done);
}

void tst_AreaChanges::settingsAreSwitches()
{
    Rig l_rig;
    for (auto l_switch = akashi::areaSwitches().begin(); l_switch != akashi::areaSwitches().end(); ++l_switch) {
        const bool l_before = l_rig.area().settings().*l_switch.value();
        QVERIFY(!l_rig.controls.changeSetting(l_rig.actor(), 0, {l_switch.key(), l_before}).is_done);
        QVERIFY(l_rig.controls.changeSetting(l_rig.actor(), 0, {l_switch.key(), !l_before}).is_done);
        QCOMPARE(l_rig.area().settings().*l_switch.value(), !l_before);
    }
    l_rig.received(1);
    QVERIFY(l_rig.controls.changeSetting(l_rig.actor(), 0, {"background_locked", false}).is_done);
    QCOMPARE(l_rig.received(1), QStringList{l_rig.notice("Anna's character unlocked the background.")});
    QVERIFY(!l_rig.controls.changeSetting(l_rig.actor(), 0, {"protected_area", true}).is_done);
    QCOMPARE(l_rig.controls.changeMessage(l_rig.actor(), 0, {"Welcome"}).text, QString("Updated this area's message."));
    QCOMPARE(l_rig.area().areaMessage(), QString("Welcome"));
}

void tst_AreaChanges::theJukeboxStopsOnlyWhenItWorked()
{
    Rig l_rig;
    akashi::Jukebox &l_jukebox = *l_rig.area().jukebox();
    QVERIFY(l_rig.controls.changeSetting(l_rig.actor(), 0, {"jukebox_enabled", true}).is_done);
    for (const QString &l_name : {"One", "Two", "Three"}) {
        l_jukebox.request(0, {l_name, l_name + ".mp3", 60});
    }
    QVERIFY(l_jukebox.pendingCount() > 0);

    bool l_fails = true;
    l_rig.actions.addView(
        "change_area_setting", 0, [&](const ActionInfo &, int, QVariantMap &) -> bool { return l_fails ? throw std::runtime_error("broken") : true; }, "test");
    QVERIFY(!l_rig.controls.changeSetting(l_rig.actor(), 0, {"jukebox_enabled", false}).is_done);
    QVERIFY(l_rig.area().isJukeboxEnabled());
    QVERIFY(l_jukebox.pendingCount() > 0);
    l_fails = false;
    QVERIFY(l_rig.controls.changeSetting(l_rig.actor(), 0, {"jukebox_enabled", false}).is_done);
    QCOMPARE(l_jukebox.pendingCount(), 0);
}

void tst_AreaChanges::timersRunDownOnce()
{
    using Step = akashi::TimerChange::Step;
    Rig l_rig;
    const auto l_change = [&](const akashi::TimerChange &f_change) { return l_rig.timers.change(l_rig.actor(), 0, f_change); };
    // Without a time there is nothing to start.
    QVERIFY(!l_change({1, Step::Start}).is_done);
    QVERIFY(!l_change({5, Step::Set, 1000}).is_done);
    QCOMPARE(l_change({1, Step::Set, 300000}).text, QString("Set timer 1 to 00:05:00."));
    QCOMPARE(l_rig.received(1).first(), QString("TI:1|2"));
    QVERIFY(l_rig.received(2).isEmpty());

    QTest::qWait(30);
    QVERIFY(l_change({1, Step::Pause}).is_done);
    const qint64 l_left = l_rig.area().timer(1)->remaining();
    QVERIFY(l_left < 300000);
    QTest::qWait(30);
    QCOMPARE(l_rig.area().timer(1)->remaining(), l_left);
    // A second pause changes nothing.
    QVERIFY(l_change({1, Step::Pause}).is_done);
    QCOMPARE(l_rig.area().timer(1)->remaining(), l_left);
    QVERIFY(l_change({1, Step::Start}).is_done);
    QVERIFY(l_rig.area().timer(1)->isRunning());
    QVERIFY(l_change({1, Step::Hide}).is_done);
    QVERIFY(!l_rig.area().timer(1)->isRunning());

    QVERIFY(l_change({2, Step::Set, 20}).is_done);
    QTRY_VERIFY(!l_rig.area().timer(2)->isRunning());
    QTest::qWait(30);
    QVERIFY(!l_rig.area().timer(2)->isRunning());
}

void tst_AreaChanges::theTimerOfTheServerReachesEverybody()
{
    using Step = akashi::TimerChange::Step;
    Rig l_rig;
    l_rig.clients[0]->person().advanceStage(akashi::ClientPerson::Stage::Joined);
    l_rig.clients[2]->person().advanceStage(akashi::ClientPerson::Stage::Joined);
    QVERIFY(l_rig.timers.change(l_rig.actor(), 0, {0, Step::Set, 60000}).is_done);
    QVERIFY(l_rig.world.timer().isRunning());
    QVERIFY(l_rig.received(2).contains("TI:0|2"));
    // Bob has not joined yet, and gets it when he does.
    QVERIFY(l_rig.received(1).isEmpty());

    // A plugin cannot get at it through a timer of the area.
    l_rig.actions.addChange("change_timer", 0, [](const ActionInfo &, QVariantMap &f_values) { f_values["timer"] = 0; }, "test");
    QVERIFY(!l_rig.timers.change(l_rig.actor(), 0, {1, Step::Hide}).is_done);
    QVERIFY(l_rig.world.timer().isRunning());
}

void tst_AreaChanges::notecardsStaySecret()
{
    Rig l_rig;
    QVERIFY(!l_rig.notecards.reveal(l_rig.actor(), 0).is_done);
    QVERIFY(l_rig.notecards.write(l_rig.actor(), 0, {"It was Bob"}).is_done);
    QCOMPARE(l_rig.received(1), QStringList{l_rig.notice("Anna's character wrote a note card.")});
    QVERIFY(l_rig.notecards.write(l_rig.actor(1), 0, {"It was Anna"}).is_done);
    QVERIFY(l_rig.notecards.write(l_rig.actor(1), 0, {}).is_done);
    l_rig.received(1);
    QVERIFY(l_rig.notecards.reveal(l_rig.actor(), 0).is_done);
    QCOMPARE(l_rig.received(1), QStringList{l_rig.notice("Note cards have been revealed.\nAnna's character: It was Bob\n")});
    QVERIFY(!l_rig.notecards.reveal(l_rig.actor(), 0).is_done);
}

void tst_AreaChanges::aTestimonyFromStartToEnd()
{
    using State = akashi::TestimonyRecorder::State;
    Rig l_rig;
    akashi::TestimonyRecorder &l_recorder = *l_rig.area().testimonyRecorder();
    const auto l_change = [&](State f_state) { return l_rig.testimony.changeState(l_rig.actor(), 0, {f_state}); };
    QVERIFY(!l_change(State::Playback).is_done);
    QVERIFY(l_change(State::Recording).is_done);
    QVERIFY(!l_change(State::Recording).is_done);
    for (const QString &l_text : {"Title", "One", "Two"}) {
        QStringList l_fields(15);
        l_fields[4] = l_text;
        l_recorder.record(akashi::Statement(l_fields));
    }
    QVERIFY(l_change(State::Stopped).is_done);
    QCOMPARE(l_rig.received(1), QStringList{"RT:testimony1|1"});
    QVERIFY(l_change(State::Playback).is_done);
    QCOMPARE(l_rig.received(1).first(), QString("RT:testimony2|0"));

    // The title and the only statement stay.
    QVERIFY(!l_rig.testimony.removeStatement(l_rig.actor(), 0, {0}).is_done);
    QVERIFY(!l_rig.testimony.removeStatement(l_rig.actor(), 0, {3}).is_done);
    QVERIFY(l_rig.testimony.removeStatement(l_rig.actor(), 0, {1}).is_done);
    QCOMPARE(l_recorder.statementAt(1)->message(), QString("Two"));
    QVERIFY(!l_rig.testimony.removeStatement(l_rig.actor(), 0, {1}).is_done);

    // What cannot be loaded leaves the testimony alone.
    QVERIFY(!l_rig.testimony.load(l_rig.actor(), 0, {"../secret"}).is_done);
    QCOMPARE(l_recorder.statementCount(), 2);
}

void tst_AreaChanges::everyIdentityOfSomebodyIsAway()
{
    Rig l_rig;
    akashi::ClientIdentity &l_first = l_rig.clients[0]->identity();
    akashi::ClientIdentity &l_second = l_rig.addIdentity(0, 1);
    l_first.setShowname("Anna");
    l_second.setShowname("Judge");
    l_rig.clients[0]->person().setAfk(true);
    l_rig.clients[0]->person().setAfk(true);
    QCOMPARE(l_first.showname(), QString("Anna [AFK]"));
    QCOMPARE(l_second.showname(), QString("Judge [AFK]"));
    l_rig.clients[0]->person().setAfk(false);
    QCOMPARE(l_first.showname(), QString("Anna"));
    QCOMPARE(l_second.showname(), QString("Judge"));
}

}
}

QTEST_GUILESS_MAIN(tests::unittests::tst_AreaChanges)

#include "tst_area_changes.moc"
