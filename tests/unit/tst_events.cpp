// AI-generated: written by Claude.
#include "core/events.h"
#include "world/area.h"
#include "world/floor.h"
#include "world/rule_registry.h"
#include "world/world.h"

#include <QRegularExpression>
#include <QSettings>
#include <QTest>

#include <stdexcept>

using akashi::ActionDone;
using akashi::ActionInfo;
using akashi::Actor;

namespace tests {
namespace unittests {

struct Rig
{
    akashi::RuleRegistry rules;
    QSettings areas_ini{QStringLiteral("tst_events_blank_areas.ini"), QSettings::IniFormat};
    akashi::World world{&rules, &areas_ini};
    akashi::Events events{world};
    QStringList seen;

    Rig()
    {
        world.createFloor("Floor");
        world.createArea("Second", 0);
    }

    // For std::variant, which cannot pick the type of an ActionDone itself.
    akashi::RuleFunction ruleNote(const QString &f_text) { return akashi::RuleFunction(std::in_place_type<ActionDone>, note(f_text)); }
    ActionDone note(const QString &f_text)
    {
        return [this, f_text](const ActionInfo &) { seen.append(f_text); };
    }
    void tell(const QString &f_event, int f_area = -1) { events.tell(f_event, Actor::server("Test"), world.areaById(f_area), {}); }
};

class tst_Events : public QObject
{
    Q_OBJECT

  private Q_SLOTS:
    void theLowerOrderComesFirst();
    void aStoppedPluginIsNotCalledAgain();
    void observersCanBeAddedOnTheWay();
    void observersGetEverything();
    void oneFailureStopsNobodyElse();
    void theRulesOfTheAreaComeFirst();
    void aStructBecomesValues();
};

void tst_Events::theLowerOrderComesFirst()
{
    Rig l_rig;
    QVERIFY(l_rig.events.addObserver("rolled", 5, l_rig.note("late"), "a"));
    QVERIFY(l_rig.events.addObserver("rolled", 0, l_rig.note("first"), "a"));
    QVERIFY(l_rig.events.addObserver("rolled", 0, l_rig.note("second"), "b"));
    QVERIFY(l_rig.events.addObserver("other", 0, l_rig.note("other"), "b"));
    QVERIFY(!l_rig.events.addObserver("", 0, l_rig.note("nameless"), "b"));
    QVERIFY(!l_rig.events.addObserver("rolled", 0, nullptr, "b"));
    l_rig.tell("rolled");
    l_rig.tell("nobody listens");
    QCOMPARE(l_rig.seen, QStringList({"first", "second", "late"}));
}

void tst_Events::aStoppedPluginIsNotCalledAgain()
{
    Rig l_rig;
    // The first observer stops the plugin that the second one belongs to.
    l_rig.events.addObserver("rolled", 0, [&](const ActionInfo &) { l_rig.events.unregisterAll("stopped"); }, "other");
    l_rig.events.addObserver("rolled", 1, l_rig.note("stopped"), "stopped");
    l_rig.events.addObserver("rolled", 2, l_rig.note("other"), "other");
    l_rig.tell("rolled");
    QCOMPARE(l_rig.seen, QStringList("other"));
}

void tst_Events::observersCanBeAddedOnTheWay()
{
    Rig l_rig;
    l_rig.events.addObserver("rolled", 0, [&](const ActionInfo &) { l_rig.events.addObserver("rolled", 1, l_rig.note("new"), "test"); }, "test");
    l_rig.tell("rolled");
    QVERIFY(l_rig.seen.isEmpty());
    for (int i = 0; i < 64; ++i) {
        l_rig.tell("rolled");
    }
    QCOMPARE(l_rig.seen.size(), 64 * 65 / 2);
}

void tst_Events::observersGetEverything()
{
    Rig l_rig;
    ActionInfo l_seen;
    l_rig.events.addObserver("modcall", 0, [&](const ActionInfo &f_info) { l_seen = f_info; }, "test");
    const Actor l_actor{.client_session_id = 9, .client_identity_id = 7, .character = "Phoenix"};
    l_rig.events.tell(akashi::ModcallEvent{.area_name = "Second", .reason = "Spam"}, l_actor, l_rig.world.areaById(1));
    QCOMPARE(l_seen.action, QString("modcall"));
    QCOMPARE(l_seen.area_id, 1);
    QCOMPARE(l_seen.actor.client_session_id, 9);
    QCOMPARE(l_seen.actor.client_identity_id, 7);
    QCOMPARE(l_seen.values, QVariantMap({{"area_name", "Second"}, {"reason", "Spam"}}));
    l_rig.events.tell(akashi::ModcallEvent{}, l_actor);
    QCOMPARE(l_seen.area_id, -1);
}

void tst_Events::oneFailureStopsNobodyElse()
{
    Rig l_rig;
    l_rig.events.addObserver("rolled", 0, [](const ActionInfo &) { throw std::runtime_error("broken dice"); }, "dice");
    l_rig.events.addObserver("rolled", 1, l_rig.note("other"), "other");
    QTest::ignoreMessage(QtCriticalMsg, QRegularExpression("The plugin dice failed in rolled.*broken dice"));
    l_rig.tell("rolled");
    QCOMPARE(l_rig.seen, QStringList("other"));
}

void tst_Events::theRulesOfTheAreaComeFirst()
{
    Rig l_rig;
    const auto l_rule = [&](const QString &f_name, const akashi::RuleFunction &f_function) { return akashi::AreaRule{.action = "rolled", .rule = f_name, .settings = {}, .owner_id = "test", .function = f_function}; };
    l_rig.world.floorById(0)->rules.append(l_rule("greet", l_rig.ruleNote("floor")));
    l_rig.world.floorById(0)->rules.append(l_rule("count", l_rig.ruleNote("count")));
    l_rig.world.areaById(1)->rules().append(l_rule("greet", l_rig.ruleNote("area")));
    // It cannot refuse what has happened.
    l_rig.world.floorById(0)->rules.append(l_rule("no", akashi::ActionCheck([](const ActionInfo &) { return akashi::Refusal("No."); })));
    l_rig.events.addObserver("rolled", 0, l_rig.note("plugin"), "test");
    l_rig.tell("rolled", 0);
    QCOMPARE(std::exchange(l_rig.seen, {}), QStringList({"floor", "count", "plugin"}));
    l_rig.tell("rolled", 1);
    QCOMPARE(std::exchange(l_rig.seen, {}), QStringList({"area", "count", "plugin"}));
    l_rig.tell("rolled");
    QCOMPARE(l_rig.seen, QStringList("plugin"));
}

void tst_Events::aStructBecomesValues()
{
    const QVariantMap l_gone = akashi::eventToMap(akashi::PlayerDisconnectedEvent{.was_joined = true, .hwid = "abc"});
    QCOMPARE(l_gone, QVariantMap({{"was_joined", true}, {"hwid", "abc"}}));
    QVERIFY(akashi::eventToMap(akashi::ConfigReloadedEvent()).isEmpty());
}

}
}

QTEST_GUILESS_MAIN(tests::unittests::tst_Events)

#include "tst_events.moc"
