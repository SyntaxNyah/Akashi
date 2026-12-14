// AI-generated: written by Claude.
#include "akashi/log_event.h"
#include "core/actions.h"
#include "core/actions/music_actions.h"
#include "core/character_list.h"
#include "core/client_identity.h"
#include "core/client_session.h"
#include "core/player_directory.h"
#include "log/log.h"
#include "testtools/fake_connection.h"
#include "world/area.h"
#include "world/rule_registry.h"
#include "world/world.h"

#include <QRegularExpression>
#include <QSettings>
#include <QSignalSpy>
#include <QTest>

namespace tests {
namespace unittests {

using akashi::Action;
using akashi::ActionInfo;
using akashi::Actor;
using akashi::Refusal;

struct Write
{
    Q_GADGET
    Q_PROPERTY(QString text MEMBER text)
    Q_PROPERTY(int times MEMBER times)

  public:
    QString text;
    int times = 1;
};

static const QString WRITE = "write";

struct Rig
{
    akashi::RuleRegistry rules;
    QSettings areas_ini{QStringLiteral("tst_actions_blank_areas.ini"), QSettings::IniFormat};
    akashi::World world{&rules, &areas_ini};
    akashi::PlayerDirectory players;
    akashi::CharacterList characters;
    akashi::Log log;
    akashi::Actions actions{world, players, log};
    QList<akashi::FakeConnection *> connections;
    QList<akashi::ClientSession *> clients;
    Actor server = Actor::server("Server");

    Rig()
    {
        world.createFloor("Floor");
        world.createArea("Second", 0);
        actions.add<Write>(WRITE, std::bind_front(&Rig::doWrite, this));
        players.setCapacity(5);
        for (int i = 0; i < 2; ++i) {
            connections.append(new akashi::FakeConnection(true));
            clients.append(new akashi::ClientSession({.identity = {.world = &world, .characters = &characters}}, connections.last(), players.takeId()));
            clients.last()->identity().setAreaId(0);
            world.areaById(0)->enter(-1, i);
            players.addClient(&clients.last()->person());
        }
    }
    ~Rig() { qDeleteAll(clients); }

    void moveTo(int f_area, akashi::ClientSession *f_client)
    {
        world.areaById(f_client->identity().areaId())->leave(-1, f_client->identity().id());
        f_client->identity().setAreaId(f_area);
        world.areaById(f_area)->enter(-1, f_client->identity().id());
    }

    // Runs once while the area is changed, and can still refuse.
    std::function<Refusal()> on_change;

    // Writes into the area's description, so a test sees what was done.
    akashi::Outcome doWrite(const Actor &f_actor, int f_area_id, Write f_write)
    {
        const auto l_permission = [&](const akashi::ClientIdentity &) { return f_write.text == "secret" ? Refusal("Not for players.") : std::nullopt; };
        const auto l_change = [&](Action &f_action) -> Refusal {
            if (f_write.text.isEmpty()) {
                return "Nothing to write.";
            }
            f_action.area().changeDoc(f_write.text.repeated(f_write.times));
            f_action.log("test", f_write.text);
            f_action.answer("written");
            const auto l_on_change = std::exchange(on_change, nullptr);
            return l_on_change ? l_on_change() : std::nullopt;
        };
        const auto l_packets = [&](const Write &f_seen, const akashi::ClientIdentity &) -> QList<akashi::Packet> { return {akashi::Packet("TEST", {f_actor.displayName(), f_seen.text})}; };
        return actions.run(WRITE, f_actor, f_area_id, f_write, l_permission, l_change, l_packets);
    }
    Refusal write(const Actor &f_actor, int f_area_id, const Write &f_write)
    {
        const akashi::Outcome l_outcome = doWrite(f_actor, f_area_id, f_write);
        return l_outcome.is_done ? std::nullopt : Refusal(l_outcome.text);
    }

    QString document(int f_area = 0) const { return world.areaById(f_area)->document(); }
    QStringList received(int f_client) const
    {
        QStringList l_texts;
        for (const akashi::Packet &l_packet : connections[f_client]->written) {
            if (l_packet.header() == "TEST") {
                l_texts.append(l_packet.fields().join('|'));
            }
        }
        return l_texts;
    }
};

class tst_Actions : public QObject
{
    Q_OBJECT

  private Q_SLOTS:
    void everyStepRunsInOrder();
    void aRefusalStopsEverything();
    void onlyPlayersNeedPermission();
    void pluginsChangeTheValues();
    void impossibleChangesAreRefused();
    void oneClientCanSeeSomethingElse();
    void areaRulesJoinWhatPlayersDo();
    void announcementsStayInOrder();
    void endlessChainsEnd();
    void actionsRunByName();
    void hooksGoWithTheirOwner();
    void aStoppedPluginIsNotCalledAnymore();
    void aFailingPluginChangesNothing();
    void aFailedActionTakesBackWhatItStarted();
    void manyAreasAtOnce();
    void pluginsCanNameThePlayerOfASong();
    void checksSeeWhatWasAskedFor();
    void aFailedActionPutsThePlayerBack();
    void theAreaCanDisappear();
    void aPluginMayRemoveTheAreaWhileAsked();
};

void tst_Actions::everyStepRunsInOrder()
{
    Rig l_rig;
    QStringList l_steps;
    QVERIFY(l_rig.actions.addChange("write", 0, [&](const ActionInfo &, QVariantMap &) { l_steps << "change"; }, "test"));
    QVERIFY(l_rig.actions.addCheck("write", 10, [&](const ActionInfo &) -> Refusal { l_steps << "check 2"; return std::nullopt; }, "test"));
    QVERIFY(l_rig.actions.addCheck("write", 5, [&](const ActionInfo &) -> Refusal { l_steps << "check 1"; return std::nullopt; }, "test"));
    QVERIFY(l_rig.actions.addView("write", 0, [&](const ActionInfo &, int f_client, QVariantMap &) { l_steps << QString("view %1").arg(f_client); return true; }, "test"));
    QVERIFY(l_rig.actions.addDone("write", 0, [&](const ActionInfo &f_info) {
        l_steps << "done";
        QCOMPARE(f_info.action, QString("write"));
        QCOMPARE(f_info.area_id, 0);
        QCOMPARE(f_info.actor.displayName(), QString("Server"));
        QCOMPARE(f_info.values, QVariantMap({{"text", "hello"}, {"times", 2}})); }, "test"));

    const Write l_action{"hello", 2};
    l_rig.on_change = [&]() -> Refusal { l_steps << "change the area"; return std::nullopt; };
    QCOMPARE(l_rig.write(l_rig.server, 0, l_action), Refusal());
    QCOMPARE(l_steps, QStringList({"change", "check 1", "check 2", "change the area", "view 0", "view 1", "done"}));
    QCOMPARE(l_rig.document(), QString("hellohello"));
    QCOMPARE(l_rig.received(0), QStringList("Server|hello"));
    const QList<akashi::LogEntry> l_log = l_rig.log.recent(l_rig.world.areaById(0)->name());
    QCOMPARE(l_log.size(), 1);
    QCOMPARE(l_log.first().values.value("message"), QString("hello"));
    QCOMPARE(l_log.first().values.value("char_name"), QString("Server"));

    // Only the area hears of it.
    l_rig.actions.unregisterAll("test");
    l_rig.moveTo(1, l_rig.clients[1]);
    QCOMPARE(l_rig.write(l_rig.server, 0, Write{"again"}), Refusal());
    QCOMPARE(l_rig.received(1).size(), 1);
}

void tst_Actions::aRefusalStopsEverything()
{
    Rig l_rig;
    bool l_told = false;
    l_rig.actions.addDone("write", 0, [&](const ActionInfo &) { l_told = true; }, "test");
    QCOMPARE(l_rig.write(l_rig.server, 0, Write{}), Refusal("Nothing to write."));
    QCOMPARE(l_rig.write(l_rig.server, 99, Write{"x"}), Refusal("The area or the player is not there anymore."));
    l_rig.actions.addCheck("write", 0, [](const ActionInfo &f_info) { return f_info.values["text"] == "bad" ? Refusal("Mind your words.") : std::nullopt; }, "test");
    QCOMPARE(l_rig.write(l_rig.server, 0, Write{"bad"}), Refusal("Mind your words."));
    QVERIFY(!l_told);
    QVERIFY(l_rig.received(0).isEmpty());
    QVERIFY(!l_rig.document().contains("bad"));
}

void tst_Actions::onlyPlayersNeedPermission()
{
    Rig l_rig;
    QCOMPARE(l_rig.write({.client_session_id = 0, .client_identity_id = 0}, 0, Write{"secret"}), Refusal("Not for players."));
    QCOMPARE(l_rig.write({.client_session_id = 4, .client_identity_id = 4}, 0, Write{"x"}), Refusal("The area or the player is not there anymore."));
    QCOMPARE(l_rig.write(l_rig.server, 0, Write{"secret"}), Refusal());
}

void tst_Actions::pluginsChangeTheValues()
{
    Rig l_rig;
    l_rig.actions.addChange("write", 0, [](const ActionInfo &, QVariantMap &f_values) { f_values["text"] = f_values["text"].toString() + "!"; }, "test");
    // Text is turned into what the value holds, and the next one sees it so.
    l_rig.actions.addChange("write", 1, [](const ActionInfo &f_info, QVariantMap &f_values) {
        QCOMPARE(f_info.values["text"].toString(), QString("hello!"));
        f_values["times"] = "3"; }, "test");
    const Write l_action{"hello"};
    QCOMPARE(l_rig.write(l_rig.server, 0, l_action), Refusal());
    QCOMPARE(l_rig.document(), QString("hello!hello!hello!"));
}

void tst_Actions::impossibleChangesAreRefused()
{
    Rig l_rig;
    QString l_name = "txet";
    l_rig.actions.addChange("write", 0, [&](const ActionInfo &, QVariantMap &f_values) { f_values[l_name] = "three"; }, "test");
    QTest::ignoreMessage(QtCriticalMsg, QRegularExpression("The plugin test failed in write: it gave values"));
    QVERIFY(l_rig.write(l_rig.server, 0, Write{"x"}));
    l_name = "times";
    QTest::ignoreMessage(QtCriticalMsg, QRegularExpression("The plugin test failed in write: it gave values"));
    QVERIFY(l_rig.write(l_rig.server, 0, Write{"x"}));
    QVERIFY(l_rig.received(0).isEmpty());

    l_rig.actions.unregisterAll("test");
    l_rig.actions.addView("write", 0, [](const ActionInfo &, int, QVariantMap &f_values) { f_values["txet"] = "x"; return true; }, "test");
    QTest::ignoreMessage(QtCriticalMsg, QRegularExpression("The plugin test failed in write: it gave values"));
    QVERIFY(l_rig.write(l_rig.server, 0, Write{"x"}));
    QVERIFY(!l_rig.document().contains("x"));
}

void tst_Actions::oneClientCanSeeSomethingElse()
{
    Rig l_rig;
    l_rig.actions.addView("write", 0, [](const ActionInfo &, int f_client, QVariantMap &f_values) {
        if (f_client == 1) {
            f_values["text"] = "(hidden)";
        }
        return true; }, "test");
    l_rig.write(l_rig.server, 0, Write{"hello"});
    QCOMPARE(l_rig.received(0), QStringList("Server|hello"));
    QCOMPARE(l_rig.received(1), QStringList("Server|(hidden)"));
    l_rig.actions.addView("write", 1, [](const ActionInfo &, int f_client, QVariantMap &) { return f_client != 1; }, "test");
    l_rig.write(l_rig.server, 0, Write{"again"});
    QCOMPARE(l_rig.received(0).size(), 2);
    QCOMPARE(l_rig.received(1).size(), 1);
    QCOMPARE(l_rig.document(), QString("again"));
}

void tst_Actions::areaRulesJoinWhatPlayersDo()
{
    Rig l_rig;
    QStringList l_seen;
    const auto l_add = [](QVector<akashi::AreaRule> &f_rules, const QString &f_name, const akashi::RuleFunction &f_function, const QVariantMap &f_settings = {}) {
        f_rules.append({.action = "write", .rule = f_name, .settings = f_settings, .owner_id = "test", .function = f_function});
    };
    QVector<akashi::AreaRule> &l_floor = l_rig.world.floorById(0)->rules;
    QVector<akashi::AreaRule> &l_area = l_rig.world.areaById(0)->rules();
    l_add(l_floor, "no", akashi::ActionCheck([](const ActionInfo &f_info) { return f_info.values["text"] == "no" ? Refusal("The floor says no.") : std::nullopt; }));
    l_add(l_floor, "twice", akashi::ActionChange([](const ActionInfo &, QVariantMap &f_values) { f_values["times"] = 2; }), {{"when.text", "again"}});
    l_add(l_floor, "seen", akashi::RuleFunction(std::in_place_type<akashi::ActionDone>, [&](const ActionInfo &f_info) { l_seen << f_info.actor.character + ":" + f_info.values["text"].toString(); }));
    // One of a plugin that is not there.
    l_add(l_floor, "missing", {});

    const Actor l_player{.client_session_id = 0, .client_identity_id = 0, .character = "Phoenix"};
    QCOMPARE(l_rig.write(l_player, 0, Write{"no"}), Refusal("The floor says no."));
    QVERIFY(l_seen.isEmpty());
    QCOMPARE(l_rig.write(l_player, 0, Write{"yes"}), Refusal());
    QCOMPARE(l_rig.document(), QString("yes"));
    // "when.text" picks what it is for.
    QCOMPARE(l_rig.write(l_player, 0, Write{"again"}), Refusal());
    QCOMPARE(l_rig.document(), QString("againagain"));
    // The rules are about players. The server only tells them.
    QCOMPARE(l_rig.write(l_rig.server, 0, Write{"no"}), Refusal());
    QCOMPARE(l_seen, QStringList({"Phoenix:yes", "Phoenix:again", ":no"}));
    // The area has its own rule of that name.
    l_add(l_area, "no", akashi::ActionCheck([](const ActionInfo &) { return Refusal(); }));
    QCOMPARE(l_rig.write(l_player, 0, Write{"no"}), Refusal());
}

void tst_Actions::announcementsStayInOrder()
{
    Rig l_rig;
    QStringList l_first;
    QStringList l_second;
    // One plugin answers, and the other hears the question before the answer.
    l_rig.actions.addDone("write", 0, [&](const ActionInfo &f_info) {
        l_first << f_info.values["text"].toString();
        if (f_info.values["text"] == "question") {
            QCOMPARE(l_rig.write(Actor::server("Bot"), 0, Write{"answer"}), Refusal());
            QCOMPARE(l_rig.document(), QString("answer")); // done at once
        } }, "test");
    l_rig.actions.addDone("write", 1, [&](const ActionInfo &f_info) { l_second << f_info.values["text"].toString(); }, "test");
    l_rig.write(l_rig.server, 0, Write{"question"});
    QCOMPARE(l_first, QStringList({"question", "answer"}));
    QCOMPARE(l_second, QStringList({"question", "answer"}));
    QCOMPARE(l_rig.received(0), QStringList({"Server|question", "Bot|answer"}));

    // The same for what is set off while the action is applied.
    const Write l_outer{"outer"};
    l_rig.on_change = [&] { return l_rig.write(l_rig.server, 0, Write{"inner"}); };
    l_rig.write(l_rig.server, 0, l_outer);
    QCOMPARE(l_second.mid(2), QStringList({"outer", "inner"}));
}

void tst_Actions::endlessChainsEnd()
{
    Rig l_rig;
    int l_count = 0;
    l_rig.actions.addDone("write", 0, [&](const ActionInfo &) {
        ++l_count;
        l_rig.write(l_rig.server, 0, Write{"more"}); }, "test");
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("too many actions in a row"));
    l_rig.write(l_rig.server, 0, Write{"start"});
    QCOMPARE(l_count, 8);

    // It starts from the beginning the next time.
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("too many actions in a row"));
    l_rig.write(l_rig.server, 0, Write{"start"});
    QCOMPARE(l_count, 16);

    l_rig.actions.unregisterAll("test");
    l_rig.actions.addCheck("write", 0, [&](const ActionInfo &) { return l_rig.write(l_rig.server, 0, Write{"more"}); }, "test");
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("too many actions in a row"));
    QVERIFY(l_rig.write(l_rig.server, 0, Write{"start"}));
}

void tst_Actions::actionsRunByName()
{
    Rig l_rig;
    QCOMPARE(l_rig.actions.names(), QStringList("write"));
    QCOMPARE(l_rig.actions.perform(l_rig.server, 0, "write", {{"text", "hi"}}).text, "written");
    QCOMPARE(l_rig.document(), QString("hi"));
    QCOMPARE(l_rig.actions.perform(l_rig.server, 0, "write", {{"txt", "hi"}}).text, "The action write takes only: text, times.");
    QVERIFY(!l_rig.actions.perform(l_rig.server, 0, "wirte", {}).is_done);
    QVERIFY(!l_rig.actions.addDone("wirte", 0, [](const ActionInfo &) {}, "test"));
}

void tst_Actions::hooksGoWithTheirOwner()
{
    Rig l_rig;
    l_rig.actions.addCheck("write", 0, [](const ActionInfo &) { return Refusal("No."); }, "plugin");
    QVERIFY(l_rig.write(l_rig.server, 0, Write{"x"}));
    l_rig.actions.unregisterAll("plugin");
    QVERIFY(!l_rig.write(l_rig.server, 0, Write{"x"}));
}

void tst_Actions::aPluginMayRemoveTheAreaWhileAsked()
{
    Rig l_rig;
    QVector<int> l_mapping;
    for (akashi::ClientSession *l_client : std::as_const(l_rig.clients)) {
        l_client->identity().setAreaId(0);
    }
    bool l_applied = false;
    l_rig.actions.addCheck("write", 0, [&](const ActionInfo &) -> Refusal {
        l_rig.world.removeArea(1, l_mapping);
        return std::nullopt; }, "test");
    const Write l_action{"x"};
    l_rig.on_change = [&]() -> Refusal { l_applied = true; return std::nullopt; };
    QCOMPARE(l_rig.write(l_rig.server, 1, l_action), Refusal("The area or the player is not there anymore."));
    QVERIFY(!l_applied);
}

void tst_Actions::aStoppedPluginIsNotCalledAnymore()
{
    Rig l_rig;
    int l_calls = 0;
    l_rig.actions.addDone("write", 0, [&](const ActionInfo &) { l_rig.actions.unregisterAll("stopped"); }, "test");
    l_rig.actions.addDone("write", 1, [&](const ActionInfo &) { ++l_calls; }, "stopped");
    l_rig.actions.addDone("write", 2, [&](const ActionInfo &) { l_calls += 10; }, "test");
    QCOMPARE(l_rig.write(l_rig.server, 0, Write{"x"}), Refusal());
    QCOMPARE(l_calls, 10);
}

void tst_Actions::aFailingPluginChangesNothing()
{
    Rig l_rig;
    l_rig.write(l_rig.server, 0, Write{"before"});
    l_rig.world.areaById(0)->setStatus("CASING");
    QSignalSpy l_status(l_rig.world.areaById(0), &akashi::Area::statusChanged);
    const Refusal l_failed("The plugin bad failed, so this was not done.");
    const auto l_try = [&] {
        QTest::ignoreMessage(QtCriticalMsg, QRegularExpression("The plugin bad failed in write: broken"));
        l_rig.on_change = [&]() -> Refusal { l_rig.world.areaById(0)->setStatus("IDLE"); return std::nullopt; };
        QCOMPARE(l_rig.write(l_rig.server, 0, Write{"x"}), l_failed);
        QCOMPARE(l_rig.document(), QString("before"));
        QCOMPARE(l_rig.world.areaById(0)->status(), QString("CASING"));
        QCOMPARE(l_rig.received(0), QStringList("Server|before"));
        QCOMPARE(l_rig.log.recent(l_rig.world.areaById(0)->name()).size(), 1);
        l_rig.actions.unregisterAll("bad");
    };
    l_rig.actions.addChange("write", 0, [](const ActionInfo &, QVariantMap &f_values) { f_values["text"] = "half"; throw std::runtime_error("broken"); }, "bad");
    l_try();
    l_rig.actions.addCheck("write", 0, [](const ActionInfo &) -> Refusal { throw std::runtime_error("broken"); }, "bad");
    l_try();
    QCOMPARE(l_status.size(), 0);
    // This one fails for the second client, when the area was changed already.
    l_rig.actions.addView("write", 0, [](const ActionInfo &, int f_client, QVariantMap &) { return f_client == 0 ? true : throw std::runtime_error("broken"); }, "bad");
    l_try();
    // The area list heard of the change, and of the way back.
    QCOMPARE(l_status.size(), 2);

    // After everybody was told it has happened, whoever fails then.
    int l_heard = 0;
    l_rig.actions.addDone("write", 0, [](const ActionInfo &) { throw 5; }, "bad");
    l_rig.actions.addDone("write", 1, [&](const ActionInfo &) { ++l_heard; }, "good");
    QTest::ignoreMessage(QtCriticalMsg, QRegularExpression("The plugin bad failed in write: unknown error"));
    QCOMPARE(l_rig.write(l_rig.server, 0, Write{"after"}), Refusal());
    QCOMPARE(l_heard, 1);
    QCOMPARE(l_rig.received(1), QStringList({"Server|before", "Server|after"}));
}

void tst_Actions::aFailedActionTakesBackWhatItStarted()
{
    Rig l_rig;
    l_rig.write(l_rig.server, 1, Write{"old"});
    QStringList l_heard;
    l_rig.actions.addDone("write", 0, [&](const ActionInfo &f_info) { l_heard << f_info.values["text"].toString(); }, "test");
    l_rig.on_change = [&]() -> Refusal {
        l_rig.write(l_rig.server, 1, Write{"inner"});
        return l_rig.document(1) == "inner" ? Refusal("Changed my mind.") : Refusal("The inner one was not done.");
    };
    QCOMPARE(l_rig.write(l_rig.server, 0, Write{"outer"}), Refusal("Changed my mind."));
    QVERIFY(!l_rig.document(0).contains("outer"));
    QCOMPARE(l_rig.document(1), QString("old"));
    QVERIFY(l_heard.isEmpty());

    // What a plugin does while it is asked is its own affair.
    l_rig.actions.addCheck("write", 0, [&](const ActionInfo &f_info) -> Refusal {
        if (f_info.values["text"] != "outer") {
            return std::nullopt;
        }
        l_rig.write(l_rig.server, 1, Write{"instead"});
        return "Not here."; }, "test");
    QCOMPARE(l_rig.write(l_rig.server, 0, Write{"outer"}), Refusal("Not here."));
    QCOMPARE(l_rig.document(1), QString("instead"));
    QCOMPARE(l_heard, QStringList("instead"));
}

void tst_Actions::manyAreasAtOnce()
{
    Rig l_rig;
    for (int i = 0; i < 100; ++i) {
        l_rig.world.createArea(QString("Area %1").arg(i), 0);
    }
    l_rig.actions.addDone("write", 0, [&](const ActionInfo &f_info) {
        for (int i = 1; i <= 100 && f_info.area_id == 0; ++i) {
            QCOMPARE(l_rig.write(l_rig.server, i, Write{"everywhere"}), Refusal());
        } }, "test");
    QCOMPARE(l_rig.write(l_rig.server, 0, Write{"start"}), Refusal());
    QCOMPARE(l_rig.document(100), QString("everywhere"));
}

void tst_Actions::pluginsCanNameThePlayerOfASong()
{
    Rig l_rig;
    akashi::MusicActions l_music(l_rig.actions, l_rig.world);
    QVERIFY(l_rig.actions.addView("play_music", 0, [](const ActionInfo &f_info, int f_client, QVariantMap &f_values) {
        if (f_client == 1) {
            f_values["showname"] = "Spooky " + f_info.values["showname"].toString();
        }
        return true; }, "test"));
    QVERIFY(l_music.play(Actor::server("Bot"), 0, {.song = "a.opus", .loops = false}).is_done);
    QCOMPARE(l_rig.connections[0]->written.last().fields(), QStringList({"a.opus", "-1", "Bot", "0", "0"}));
    QCOMPARE(l_rig.connections[1]->written.last().fields(), QStringList({"a.opus", "-1", "Spooky Bot", "0", "0"}));
    QCOMPARE(l_rig.world.areaById(0)->musicPlayerBy(), QString("Bot"));

    l_rig.actions.addChange("play_music", 0, [](const ActionInfo &, QVariantMap &f_values) { f_values["showname"] = "DJ"; }, "test");
    QVERIFY(l_music.play(Actor::server("Bot"), 0, {.song = "b.opus"}).is_done);
    QCOMPARE(l_rig.world.areaById(0)->musicPlayerBy(), QString("DJ"));
}

void tst_Actions::checksSeeWhatWasAskedFor()
{
    Rig l_rig;
    l_rig.actions.addChange("write", 0, [](const ActionInfo &, QVariantMap &f_values) { f_values["text"] = "nice"; }, "test");
    l_rig.actions.addCheck("write", 0, [](const ActionInfo &f_info) -> Refusal { return f_info.values["text"] == "nice" && f_info.original["text"] == "rude" ? Refusal("I saw that.") : std::nullopt; }, "test");
    QCOMPARE(l_rig.write(l_rig.server, 0, Write{"rude"}), Refusal("I saw that."));
    QCOMPARE(l_rig.write(l_rig.server, 0, Write{"fine"}), Refusal());
}

void tst_Actions::aFailedActionPutsThePlayerBack()
{
    Rig l_rig;
    akashi::ClientIdentity *l_player = &l_rig.clients[0]->identity();
    l_player->pos = "wit";
    l_player->setShowname("Nick");
    l_player->pairing_with = 3;
    bool l_fails = true;
    const auto l_move = [&]() -> Refusal {
        l_player->pos = "def";
        l_player->setShowname("Somebody");
        l_player->pairing_with = -1;
        return l_fails ? Refusal("No.") : std::nullopt;
    };
    l_rig.on_change = l_move;
    QCOMPARE(l_rig.write({.client_session_id = 0, .client_identity_id = 0}, 0, Write{"x"}), Refusal("No."));
    QCOMPARE(l_player->pos, QString("wit"));
    QCOMPARE(l_player->showname(), QString("Nick"));
    QCOMPARE(l_player->pairing_with, 3);
    l_fails = false;
    l_rig.on_change = l_move;
    QCOMPARE(l_rig.write({.client_session_id = 0, .client_identity_id = 0}, 0, Write{"x"}), Refusal());
    QCOMPARE(l_player->pos, QString("def"));
}

void tst_Actions::theAreaCanDisappear()
{
    Rig l_rig;
    QVector<int> l_mapping;
    for (akashi::ClientSession *l_client : std::as_const(l_rig.clients)) {
        l_rig.moveTo(1, l_client);
    }
    int l_done = 0;
    l_rig.actions.addDone("write", 0, [&](const ActionInfo &f_info) {
        if (++l_done == 1) {
            // Waits for its announcement while the area in front of it goes.
            l_rig.write(l_rig.server, 1, Write{"second"});
            QCOMPARE(l_rig.world.removeArea(0, l_mapping), std::optional<QString>());
            for (akashi::ClientSession *l_client : std::as_const(l_rig.clients)) {
                l_client->identity().setAreaId(0);
            }
        }
        else {
            QCOMPARE(f_info.area_id, 0);
        } }, "test");
    l_rig.write(l_rig.server, 0, Write{"first"});
    QCOMPARE(l_done, 2);
    QCOMPARE(l_rig.received(0), QStringList("Server|second"));
}

}
}

QTEST_GUILESS_MAIN(tests::unittests::tst_Actions)

#include "tst_actions.moc"
