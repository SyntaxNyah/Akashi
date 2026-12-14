// AI-generated: written by Claude.
#include "akashi/event.h"
#include "akashi/permissions.h"
#include "core/actions/ooc_chat_actions.h"
#include "core/area_rules.h"
#include "core/authenticator_registry.h"
#include "core/character_list.h"
#include "core/client_identity.h"
#include "core/client_session.h"
#include "core/permission_registry.h"
#include "core/player_directory.h"
#include "core/server_settings.h"
#include "core/text_filter_registry.h"
#include "log/log.h"
#include "plugins/service_registry.h"
#include "settings/config_store.h"
#include "testtools/fake_connection.h"
#include "world/area.h"
#include "world/floor.h"
#include "world/rule_registry.h"
#include "world/world.h"

#include <QSettings>
#include <QTemporaryDir>
#include <QTest>

using akashi::ActionInfo;
using akashi::OocMessage;
using akashi::Refusal;
using akashi::ooc::Channel;

namespace tests {
namespace unittests {

// Three players, Anna and Bob in the first area and Cleo in the second.
struct Rig
{
    QTemporaryDir dir;
    akashi::ConfigStore config{dir.path()};
    ServerSettings settings{&config};
    akashi::ServiceRegistry services;
    akashi::RuleRegistry rules;
    QSettings areas_ini{QStringLiteral("tst_ooc_chat_blank_areas.ini"), QSettings::IniFormat};
    akashi::World world{&rules, &services, &areas_ini};
    akashi::PlayerDirectory players;
    akashi::CharacterList characters{{"Phoenix"}};
    akashi::PermissionRegistry permissions;
    akashi::AuthenticatorRegistry authenticators;
    akashi::TextFilterRegistry filters;
    akashi::Log log;
    akashi::AreaRules area_rules{world, rules, &services};
    akashi::Actions actions{world, players, area_rules, log};
    akashi::OocChatActions chat{actions, world, players, filters, settings};
    QList<akashi::FakeConnection *> connections;
    QList<akashi::ClientSession *> clients;

    Rig()
    {
        settings.declare();
        settings.server_nickname.set("Judge");
        world.createFloor("Floor");
        world.createArea("Second", 0);
        players.setCapacity(5);
        for (const QString &l_permission : {akashi::permission::ooc_chat, akashi::permission::see_ipids, akashi::permission::chat_moderator}) {
            permissions.registerPermission({.id = l_permission});
        }
        // Who is muted says the test.
        permissions.registerGrantSource("test", "test", [this](const akashi::PermissionQuery &f_query) { return !muted.contains(f_query.client_identity_id); }, "test", {akashi::permission::ooc_chat});
        const akashi::ServerParts l_parts{.world = &world, .players = &players, .characters = &characters, .settings = &settings, .rules = &rules, .area_rules = &area_rules, .text_filters = &filters, .permissions = &permissions, .authenticators = &authenticators, .services = &services};
        for (const QString &l_name : {"Anna", "Bob", "Cleo"}) {
            connections.append(new akashi::FakeConnection(true));
            connections.last()->setPeerAddress(QHostAddress(QStringLiteral("10.0.0.%1").arg(connections.size())));
            const int l_id = players.takeId();
            auto *l_client = new akashi::ClientSession(l_parts, connections.last(), l_id);
            l_client->person().ipid = "ipid of " + l_client->person().address.toString();
            l_client->identity().setOocName(l_name);
            l_client->identity().setAreaId(l_id == 2 ? 1 : 0);
            world.areaById(l_client->identity().areaId())->enter(-1, l_id);
            players.addClient(&l_client->person());
            clients.append(l_client);
        }
    }
    ~Rig() { qDeleteAll(clients); }

    QList<int> muted;

    void grant(const QString &f_permission, int f_client)
    {
        permissions.addGrant({f_permission, akashi::Audience::person(clients[f_client]->person().ipid), akashi::GrantScope::Server, -1, "core"});
    }
    akashi::Outcome say(int f_client, const OocMessage &f_message, int f_area = 0) { return chat.say(clients[f_client]->identity().actor(), f_area, f_message); }
    // Everything a player got since the last time.
    QStringList heard(int f_client)
    {
        QStringList l_packets;
        for (const akashi::Packet &l_packet : std::as_const(connections[f_client]->written)) {
            l_packets.append(l_packet.fields().join('|'));
        }
        connections[f_client]->written.clear();
        return l_packets;
    }
};

class tst_OocChat : public QObject
{
    Q_OBJECT

  private Q_SLOTS:
    void theAreaHearsPlainChat();
    void filtersAndRulesComeFirst();
    void mutedPeopleAreSilent();
    void globalChatShowsTheAddressToFew();
    void privateMessagesReachOnePlayer();
    void casemakersTalkToTheirAreas();
    void moderatorsTalkAmongThemselves();
    void pluginsSeeThePlainName();
    void aMessageStaysInItsChannel();
    void severalIdentitiesHearItOnce();
};

void tst_OocChat::theAreaHearsPlainChat()
{
    Rig l_rig;
    QStringList l_events;
    l_rig.rules.registerObserver(akashi::OocMessageEvent::id, 0, [&](const akashi::RuleContext &f_context) { l_events.append(f_context.payload["message"].toString()); });
    QVERIFY(l_rig.say(0, {.message = "hello"}).is_done);
    QCOMPARE(l_rig.heard(0), QStringList("Anna|hello|0"));
    QCOMPARE(l_rig.heard(1), QStringList("Anna|hello|0"));
    QVERIFY(l_rig.heard(2).isEmpty());
    QCOMPARE(l_events, QStringList("hello"));
    QCOMPARE(l_rig.log.recent(l_rig.world.areaById(0)->name()).size(), 1);
}

void tst_OocChat::severalIdentitiesHearItOnce()
{
    Rig l_rig;
    akashi::ClientIdentity *l_second = l_rig.clients[0]->addIdentity(l_rig.players.takeId());
    l_second->setAreaId(1);
    l_rig.players.addIdentity(l_second);
    l_rig.world.areaById(1)->enter(-1, l_second->id());

    // They hear both areas, but global chat and private messages once.
    QVERIFY(l_rig.say(1, {.message = "one"}).is_done);
    QVERIFY(l_rig.say(2, {.message = "two"}, 1).is_done);
    QCOMPARE(l_rig.heard(0), QStringList({"Bob|one|0", "Cleo|two|0"}));
    QVERIFY(l_rig.say(1, {.message = "all", .channel = Channel::Global}).is_done);
    QCOMPARE(l_rig.heard(0).size(), 1);
    l_rig.heard(1);
    QVERIFY(l_rig.say(1, {.message = "psst", .channel = Channel::Pm, .to = l_second->id()}).is_done);
    QCOMPARE(l_rig.heard(0).size(), 1);

    // What the person wants counts for all of them.
    l_rig.clients[0]->person().is_pm_muted = true;
    QCOMPARE(l_rig.say(1, {.message = "psst", .channel = Channel::Pm, .to = l_second->id()}).text, QString("That user is not receiving PMs."));
}

void tst_OocChat::filtersAndRulesComeFirst()
{
    Rig l_rig;
    l_rig.filters.registerFilter("word-filter", 100, [](const QString &f_text) -> std::optional<QString> { return f_text == "secret" ? std::nullopt : std::optional(QString(f_text).replace("bad", "***")); }, true, "core", {akashi::TextChannel::Ooc});
    QString l_original;
    l_rig.actions.addCheck("say_ooc", 0, [&](const ActionInfo &f_info) -> Refusal { l_original = f_info.original["message"].toString(); return std::nullopt; }, "test");
    l_rig.say(0, {.message = "a bad word"});
    QCOMPARE(l_rig.heard(1), QStringList("Anna|a *** word|0"));
    QCOMPARE(l_original, QString("a bad word"));

    // Dropped without a word.
    const akashi::Outcome l_dropped = l_rig.say(0, {.message = "secret"});
    QVERIFY(!l_dropped.is_done);
    QVERIFY(l_dropped.text.isEmpty());

    l_rig.world.floorById(0)->before_rules.append({akashi::AreaEvents::OocMessageSent, "test", [](const akashi::RuleContext &) -> akashi::RuleVerdict { return {false, "The gallery is silent."}; }, "test", {}});
    QCOMPARE(l_rig.say(0, {.message = "hello"}).text, QString("The gallery is silent."));
    QVERIFY(l_rig.heard(1).isEmpty());
    // The rule is about the area.
    QVERIFY(l_rig.say(0, {.message = "hello", .channel = Channel::Global}).is_done);
}

void tst_OocChat::mutedPeopleAreSilent()
{
    Rig l_rig;
    l_rig.muted = {0};
    QCOMPARE(l_rig.say(0, {.message = "hello"}).text, QString("You are OOC muted, and cannot speak."));
    QVERIFY(!l_rig.say(0, {.message = "hello", .channel = Channel::Global}).is_done);
    // Moderators keep their commands, but not the chat.
    l_rig.clients[0]->person().setAuthenticated(true);
    QVERIFY(!l_rig.say(0, {.message = "hello"}).is_done);
    QVERIFY(l_rig.say(0, {.message = "hello", .channel = Channel::Global}).is_done);
    // The server has nobody to ask for.
    QVERIFY(l_rig.chat.say(akashi::Actor::server("Bot"), 0, {.message = "hello"}).is_done);
    QCOMPARE(l_rig.heard(1).last(), QString("Bot|hello|0"));
}

void tst_OocChat::globalChatShowsTheAddressToFew()
{
    Rig l_rig;
    l_rig.grant(akashi::permission::see_ipids, 1);
    l_rig.clients[2]->person().is_advert_enabled = false;
    const QString l_area = l_rig.world.areaName(0);
    QVERIFY(l_rig.say(0, {.message = "hello", .channel = Channel::Global}).is_done);
    QCOMPARE(l_rig.heard(0), QStringList("[G][" + l_area + "]Anna|hello"));
    QCOMPARE(l_rig.heard(1), QStringList("[G][" + l_rig.clients[0]->person().ipid + "][" + l_area + "]Anna|hello"));
    QCOMPARE(l_rig.heard(2), QStringList("[G][" + l_area + "]Anna|hello"));
    l_rig.clients[2]->person().is_global_enabled = false;
    l_rig.say(0, {.message = "hello", .channel = Channel::Global});
    QVERIFY(l_rig.heard(2).isEmpty());

    l_rig.heard(1);
    l_rig.say(0, {.message = "a judge", .channel = Channel::Advert});
    QCOMPARE(l_rig.heard(1), QStringList("Judge|=== Advert ===\n[" + l_area + "] needs a judge."));
    QVERIFY(l_rig.heard(2).isEmpty());
}

void tst_OocChat::privateMessagesReachOnePlayer()
{
    Rig l_rig;
    QStringList l_events;
    l_rig.rules.registerObserver(akashi::GlobalMessageEvent::id, 0, [&](const akashi::RuleContext &f_context) { l_events << f_context.payload["channel"].toString() << f_context.payload["ipid"].toString(); });
    QCOMPARE(l_rig.say(0, {.message = "psst", .channel = Channel::Pm, .to = 2}).text, QString("PM sent to 2. Message: psst"));
    QCOMPARE(l_rig.heard(2), QStringList("Judge|Message from Anna (0): psst|1"));
    QVERIFY(l_rig.heard(0).isEmpty());
    QVERIFY(l_rig.heard(1).isEmpty());
    QCOMPARE(l_events, QStringList({"pm", l_rig.clients[0]->person().ipid}));
    QCOMPARE(l_rig.say(0, {.message = "psst", .channel = Channel::Pm, .to = 4}).text, QString("Target ID not found!"));

    l_rig.clients[2]->person().is_pm_muted = true;
    QCOMPARE(l_rig.say(0, {.message = "psst", .channel = Channel::Pm, .to = 2}).text, QString("That user is not receiving PMs."));
    // Who it goes to is decided after the plugins.
    l_rig.actions.addChange("say_ooc", 0, [](const ActionInfo &, QVariantMap &f_values) { f_values["to"] = 1; }, "test");
    QVERIFY(l_rig.say(0, {.message = "psst", .channel = Channel::Pm, .to = 2}).is_done);
    QCOMPARE(l_rig.heard(1).size(), 1);
    QVERIFY(l_rig.heard(2).isEmpty());
}

void tst_OocChat::casemakersTalkToTheirAreas()
{
    Rig l_rig;
    int l_events = 0;
    l_rig.rules.registerObserver(akashi::GlobalMessageEvent::id, 0, [&](const akashi::RuleContext &) { ++l_events; });
    QCOMPARE(l_rig.say(0, {.message = "start", .channel = Channel::Cm}, 1).text, QString("You are not CM in that area."));
    l_rig.world.areaById(1)->addOwner(0);
    QVERIFY(l_rig.say(0, {.message = "start", .channel = Channel::Cm}, 1).is_done);
    QCOMPARE(l_rig.heard(2), QStringList("[CM]Anna|start"));
    QVERIFY(l_rig.heard(1).isEmpty());

    l_rig.world.areaById(0)->addOwner(0);
    QVERIFY(l_rig.say(0, {.message = "all", .channel = Channel::OwnedAreas}).is_done);
    QCOMPARE(l_rig.heard(1), QStringList("[CM]Anna|all"));
    QCOMPARE(l_rig.heard(2), QStringList("[CM]Anna|all"));
    // One message, however many areas hear it.
    QCOMPARE(l_events, 2);
}

void tst_OocChat::moderatorsTalkAmongThemselves()
{
    Rig l_rig;
    l_rig.grant(akashi::permission::chat_moderator, 2);
    l_rig.say(0, {.message = "a", .channel = Channel::Moderators});
    l_rig.say(0, {.message = "b", .channel = Channel::GlobalModerator});
    l_rig.say(0, {.message = "c", .channel = Channel::AreaModerator});
    QCOMPARE(l_rig.heard(2), QStringList({"[M]Anna|a", "[G][" + l_rig.world.areaName(0) + "][Anna][M]|b"}));
    QCOMPARE(l_rig.heard(1), QStringList("[Anna][M]|c"));
}

void tst_OocChat::pluginsSeeThePlainName()
{
    // What spooky-names and automod do, without looking for the name in a packet.
    Rig l_rig;
    l_rig.actions.addView("say_ooc", 0, [](const ActionInfo &f_info, int f_client, QVariantMap &f_values) {
        if (f_client != f_info.actor.client_session_id) {
            f_values["name"] = "Spooky " + f_values["name"].toString();
        }
        return f_info.values["message"] != "hidden" || f_client == f_info.actor.client_session_id; }, "test");
    l_rig.say(0, {.message = "boo", .channel = Channel::Global});
    QCOMPARE(l_rig.heard(0), QStringList("[G][" + l_rig.world.areaName(0) + "]Anna|boo"));
    QCOMPARE(l_rig.heard(1), QStringList("[G][" + l_rig.world.areaName(0) + "]Spooky Anna|boo"));
    l_rig.say(0, {.message = "hidden"});
    QCOMPARE(l_rig.heard(0), QStringList("Anna|hidden|0"));
    QVERIFY(l_rig.heard(1).isEmpty());
}

void tst_OocChat::aMessageStaysInItsChannel()
{
    Rig l_rig;
    l_rig.actions.addChange("say_ooc", 0, [](const ActionInfo &, QVariantMap &f_values) { f_values["channel"] = "global"; }, "test");
    QVERIFY(!l_rig.say(0, {.message = "psst", .channel = Channel::Pm, .to = 1}).is_done);
    QVERIFY(l_rig.heard(2).isEmpty());
}

} // namespace unittests
} // namespace tests

QTEST_GUILESS_MAIN(tests::unittests::tst_OocChat)

#include "tst_ooc_chat.moc"
