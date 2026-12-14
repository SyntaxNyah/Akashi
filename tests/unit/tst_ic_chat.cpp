// AI-generated: written by Claude.
#include "akashi/permissions.h"
#include "core/actions/ic_chat_actions.h"
#include "core/authenticator_registry.h"
#include "core/character_list.h"
#include "core/client_identity.h"
#include "core/client_person.h"
#include "core/client_session.h"
#include "core/permission_registry.h"
#include "core/player_directory.h"
#include "core/server_settings.h"
#include "core/text_filter_registry.h"
#include "log/log.h"
#include "protocol/ao2/ic.h"
#include "settings/config_store.h"
#include "testtools/fake_connection.h"
#include "world/area.h"
#include "world/floodguard.h"
#include "world/floor.h"
#include "world/rule_registry.h"
#include "world/testimony_recorder.h"
#include "world/world.h"

#include <QSettings>
#include <QTemporaryDir>
#include <QTest>

#include <utility>

using akashi::ActionInfo;
using akashi::IcLine;
using akashi::Refusal;

namespace tests {
namespace unittests {

// Three players, Anna and Bob in the first area and Cleo in the second. They
// play Phoenix, Edgeworth and Maya.
struct Rig
{
    QTemporaryDir dir;
    akashi::ConfigStore config{dir.path()};
    ServerSettings settings{&config};
    akashi::RuleRegistry rules;
    QSettings areas_ini{QStringLiteral("tst_ic_chat_blank_areas.ini"), QSettings::IniFormat};
    akashi::World world{&rules, &areas_ini};
    akashi::PlayerDirectory players;
    akashi::CharacterList characters{{"Phoenix", "Edgeworth", "Maya"}};
    akashi::PermissionRegistry permissions;
    akashi::AuthenticatorRegistry authenticators;
    akashi::TextFilterRegistry filters;
    akashi::Log log;
    akashi::Actions actions{world, players, log};
    akashi::Floodguard floodguard;
    akashi::IcChatActions chat{actions, players, filters, settings, floodguard};
    QList<akashi::FakeConnection *> connections;
    QList<akashi::ClientSession *> clients;

    Rig()
    {
        settings.declare();
        settings.server_nickname.set("Judge");
        settings.message_floodguard.set(0);
        world.createFloor("Floor");
        world.createArea("Second", 0);
        players.setCapacity(5);
        for (const QString &l_permission : {akashi::permission::ic_chat, akashi::permission::area_cm}) {
            permissions.registerPermission({.id = l_permission});
        }
        // Who is muted says the test.
        permissions.registerGrantSource("test", "test", [this](const akashi::PermissionQuery &f_query) { return !muted.contains(f_query.client_identity_id); }, "test", {akashi::permission::ic_chat});
        const akashi::ClientSession::Parts l_parts{.identity = {.world = &world, .characters = &characters, .permissions = &permissions, .authenticators = &authenticators, .settings = &settings}};
        for (const QString &l_name : {"Anna", "Bob", "Cleo"}) {
            connections.append(new akashi::FakeConnection(true));
            connections.last()->setPeerAddress(QHostAddress(QStringLiteral("10.0.0.%1").arg(connections.size())));
            const int l_id = players.takeId();
            auto *l_client = new akashi::ClientSession(l_parts, connections.last(), l_id);
            l_client->person().ipid = "ipid of " + l_client->person().address.toString();
            l_client->identity().setOocName(l_name);
            l_client->identity().setAreaId(l_id == 2 ? 1 : 0);
            l_client->identity().char_id = l_id;
            l_client->identity().setCharacter(characters.nameOf(l_id));
            l_client->identity().spectator = false;
            world.areaById(l_client->identity().areaId())->enter(l_id, l_id);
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

    // What a client sends for a plain message.
    IcLine line(const QString &f_text, int f_client = 0) const
    {
        IcLine l_line;
        l_line.message_text = f_text;
        l_line.char_name = characters.nameOf(f_client);
        l_line.emote = "normal";
        l_line.side = "def";
        l_line.showname = clients[f_client]->identity().oocName();
        return l_line;
    }
    akashi::Outcome say(const IcLine &f_line, int f_client = 0)
    {
        QCoreApplication::processEvents(); // until the next message may come
        return chat.say(clients[f_client]->identity().actor(), clients[f_client]->identity().areaId(), f_line);
    }
    akashi::Outcome say(const QString &f_text, int f_client = 0) { return say(line(f_text, f_client), f_client); }

    akashi::Area &area() { return *world.areaById(0); }
    akashi::ClientIdentity &player(int f_client = 0) { return clients[f_client]->identity(); }
    void addRule(const QString &f_action, const QString &f_reason)
    {
        const akashi::ActionCheck l_check = [f_reason](const akashi::ActionInfo &) -> akashi::Refusal { return f_reason; };
        world.floorById(0)->rules.append({.action = f_action, .rule = "test", .settings = {}, .owner_id = "test", .function = l_check});
    }

    // The messages that a player got since the last time.
    QList<ao2::IcToClient> heard(int f_client)
    {
        QList<ao2::IcToClient> l_messages;
        for (const akashi::Packet &l_packet : std::as_const(connections[f_client]->written)) {
            if (l_packet.header() == "MS") {
                l_messages.append(ao2::IcToClient::read(l_packet).value_or(ao2::IcToClient()));
            }
        }
        connections[f_client]->written.clear();
        return l_messages;
    }
    QString heardText(int f_client)
    {
        QStringList l_texts;
        for (const ao2::IcToClient &l_message : heard(f_client)) {
            l_texts.append(l_message.message_text);
        }
        return l_texts.join('|');
    }
    // The last MEX that came right before a message, like "look|effects|partner".
    QString heardExtras(int f_client)
    {
        QString l_extras;
        const auto l_written = std::exchange(connections[f_client]->written, {});
        for (qsizetype i = 1; i < l_written.size(); ++i) {
            if (l_written[i].header() == "MS" && l_written[i - 1].header() == "MEX") {
                l_extras = l_written[i - 1].fields().join('|');
            }
        }
        return l_extras;
    }
    // What the server told a player.
    QString notices(int f_client) const
    {
        QStringList l_texts;
        for (const akashi::Packet &l_packet : std::as_const(connections[f_client]->written)) {
            if (l_packet.header() == "CT") {
                l_texts.append(l_packet.fields().value(1));
            }
        }
        return l_texts.join('|');
    }
};

class tst_IcChat : public QObject
{
    Q_OBJECT

  private Q_SLOTS:
    void theAreaHearsAMessage();
    void refusesBadValues();
    void bringsValuesIntoShape();
    void whoMayNotSpeakIsNotHeard();
    void nobodySaysTheSameTwice();
    void filtersComeBeforeTheRules();
    void rulesSeeAndChangeTheMessage();
    void aRefusedMessageLeavesNothingBehind();
    void partnersHaveToChooseEachOther();
    void looksGoToWhoAskedForThem();
    void aChangedMessageLosesItsExtras();
    void onlyTheLastSpeakerGoesOn();
    void evidenceCanBeRefused();
    void hiddenEvidenceIsRevealed();
    void testimonyIsRecordedAndReplayed();
    void aFailureAlsoTakesBackTheTestimony();
    void pluginsCanSpeakAndChangeWhatIsSaid();
};

void tst_IcChat::theAreaHearsAMessage()
{
    Rig l_rig;
    QStringList l_events;
    l_rig.actions.addDone("say_ic", 0, [&](const ActionInfo &f_info) { l_events << f_info.values["message"].toString() << f_info.values["char_name"].toString() << f_info.actor.character; }, "test");
    IcLine l_line = l_rig.line("  hello ");
    l_line.char_name = "Other";
    QVERIFY(l_rig.say(l_line).is_done);
    for (const int l_client : {0, 1}) {
        const QList<ao2::IcToClient> l_heard = l_rig.heard(l_client);
        QCOMPARE(l_heard.size(), 1);
        QCOMPARE(l_heard[0].message_text, QString("hello"));
        QCOMPARE(l_heard[0].char_name, QString("Other"));
        QCOMPARE(l_heard[0].char_id, 0);
        QCOMPARE(l_heard[0].showname, QString("Anna"));
        QCOMPARE(l_heard[0].other_char_id, -1);
        QCOMPARE(l_heard[0].side, QString("def"));
    }
    QVERIFY(l_rig.heard(2).isEmpty());
    QCOMPARE(l_rig.player().iniswap, QString("Other"));
    QCOMPARE(l_rig.player().showname(), QString("Anna"));
    QCOMPARE(l_rig.player().pos, QString("def"));
    // The actor has the character that the player really has.
    QCOMPARE(l_events, QStringList({"hello", "Other", "Phoenix"}));
    QCOMPARE(l_rig.log.recent(l_rig.area().name()).size(), 1);
}

void tst_IcChat::refusesBadValues()
{
    const QList<std::function<void(IcLine &)>> l_bad = {
        [](IcLine &f_line) { f_line.desk_mod = "9"; },
        [](IcLine &f_line) { f_line.emote_mod = 3; },
        [](IcLine &f_line) { f_line.flip = 2; },
        [](IcLine &f_line) { f_line.realization = 2; },
        [](IcLine &f_line) { f_line.text_color = 12; },
        [](IcLine &f_line) { f_line.immediate = 2; },
        [](IcLine &f_line) { f_line.objection_mod = "14"; },
        [](IcLine &f_line) { f_line.objection_mod = "4x"; },
        [](IcLine &f_line) { f_line.objection_mod = "-1"; },
        [](IcLine &f_line) { f_line.message_text = QString(257, 'a'); },
        [](IcLine &f_line) { f_line.has_effect_data = true; f_line.sfx_looping = 2; },
        [](IcLine &f_line) { f_line.has_effect_data = true; f_line.screenshake = 2; },
        [](IcLine &f_line) { f_line.has_effect_data = true; f_line.additive = 2; },
    };
    Rig l_rig;
    for (const auto &l_spoil : l_bad) {
        IcLine l_line = l_rig.line("hello");
        l_spoil(l_line);
        const akashi::Outcome l_outcome = l_rig.say(l_line);
        QVERIFY2(!l_outcome.is_done, qPrintable(QString::number(&l_spoil - l_bad.data())));
        QVERIFY(l_outcome.text.isEmpty()); // no real client does this
        QVERIFY(l_rig.heard(1).isEmpty());
        QVERIFY(l_rig.player().last_message.isEmpty());
    }
    IcLine l_line = l_rig.line("hello");
    l_line.evidence = 5;
    QCOMPARE(l_rig.say(l_line).text, QString("There is no such evidence."));
    l_line.showname = QString(31, 'a');
    QCOMPARE(l_rig.say(l_line).text, QString("Your showname is too long! Please limit it to under 30 characters"));
    QVERIFY(l_rig.say("hello").is_done);
}

void tst_IcChat::bringsValuesIntoShape()
{
    IcLine l_line;
    l_line.desk_mod = "chat";
    l_line.emote_mod = 4;
    l_line.objection_mod = "4&" + QString(5000, 'A');
    l_line.showname = "   ";
    QVERIFY(!l_line.tidy());
    QCOMPARE(l_line.desk_mod, QString("1"));
    QCOMPARE(l_line.emote_mod, 6);
    QCOMPARE(l_line.objection_mod.size(), 258);
    QCOMPARE(l_line.showname, QString(" "));

    Rig l_rig;
    l_rig.area().setSwitch(&akashi::AreaSettings::force_immediate, true);
    l_line = l_rig.line("now");
    l_line.emote_mod = 6;
    l_rig.say(l_line);
    const ao2::IcToClient l_heard = l_rig.heard(1).value(0);
    QCOMPARE(l_heard.emote_mod, 5);
    QCOMPARE(l_heard.immediate, 1);
}

void tst_IcChat::whoMayNotSpeakIsNotHeard()
{
    Rig l_rig;
    l_rig.muted = {0};
    QCOMPARE(l_rig.say("hello").text, QString("You cannot speak while muted."));
    l_rig.muted.clear();
    l_rig.player().spectator = true;
    QVERIFY(!l_rig.say("hello").is_done);
    l_rig.player().spectator = false;
    l_rig.area().setLockState(akashi::Area::LockState::Spectatable);
    QVERIFY(!l_rig.say("hello").is_done);
    l_rig.area().setLockState(akashi::Area::LockState::Free);
    l_rig.floodguard.start(60000);
    QVERIFY(!l_rig.say("hello").is_done);
    QVERIFY(l_rig.heard(1).isEmpty());
    QVERIFY(l_rig.player().last_message.isEmpty());
}

void tst_IcChat::nobodySaysTheSameTwice()
{
    Rig l_rig;
    QVERIFY(l_rig.say("hello").is_done);
    QVERIFY(!l_rig.say("hello").is_done);
    QVERIFY(l_rig.say("hello", 1).is_done);
    // Commands for the testimony, and nothing at all.
    for (const QString &l_text : {">", "<", ">3", ""}) {
        QVERIFY(l_rig.say(l_text).is_done);
        QVERIFY2(l_rig.say(l_text).is_done, qPrintable(l_text));
    }
}

void tst_IcChat::filtersComeBeforeTheRules()
{
    Rig l_rig;
    l_rig.filters.registerFilter("word-filter", 100, [](const QString &f_text) -> std::optional<QString> { return f_text == "secret" ? std::nullopt : std::optional(QString(f_text).replace("bad", "***")); }, true, "core", {akashi::TextChannel::Ic});
    QString l_asked;
    const akashi::ActionCheck l_check = [&](const ActionInfo &f_info) -> akashi::Refusal { l_asked = f_info.values["message"].toString(); return std::nullopt; };
    l_rig.world.floorById(0)->rules.append({.action = "say_ic", .rule = "test", .settings = {}, .owner_id = "test", .function = l_check});
    QVERIFY(l_rig.say("a bad word").is_done);
    QCOMPARE(l_asked, QString("a *** word"));
    QCOMPARE(l_rig.heardText(1), QString("a *** word"));
    // The log has what was really typed.
    QCOMPARE(l_rig.log.recent(l_rig.area().name()).last().values.value("message"), QString("a bad word"));
    QVERIFY(!l_rig.say("a bad word").is_done);

    const akashi::Outcome l_dropped = l_rig.say("secret");
    QVERIFY(!l_dropped.is_done);
    QVERIFY(l_dropped.text.isEmpty());
}

void tst_IcChat::rulesSeeAndChangeTheMessage()
{
    Rig l_rig;
    QVariantMap l_asked;
    const akashi::ActionChange l_change = [&](const ActionInfo &f_info, QVariantMap &f_values) {
        l_asked = f_info.values;
        f_values["message"] = "Ye olde " + f_values["message"].toString();
        f_values["objection_mod"] = "0";
    };
    l_rig.world.floorById(0)->rules.append({.action = "say_ic", .rule = "test", .settings = {}, .owner_id = "test", .function = l_change});
    IcLine l_line = l_rig.line("hello");
    l_line.char_name = "Other";
    l_line.objection_mod = "2";
    QVERIFY(l_rig.say(l_line).is_done);
    const ao2::IcToClient l_heard = l_rig.heard(1).value(0);
    QCOMPARE(l_heard.message_text, QString("Ye olde hello"));
    QCOMPARE(l_heard.objection_mod, QString("0"));
    QCOMPARE(l_asked["char_name"].toString(), QString("Other"));
    QCOMPARE(l_asked["objection_mod"].toString(), QString("2"));
    QCOMPARE(l_asked["showname"].toString(), QString("Anna"));
    QCOMPARE(l_asked["evidence"].toInt(), 0);
}

void tst_IcChat::aRefusedMessageLeavesNothingBehind()
{
    Rig l_rig;
    l_rig.addRule("say_ic", "The judge calls for order.");
    IcLine l_line = l_rig.line("hello");
    l_line.pair_requested = 1;
    QCOMPARE(l_rig.say(l_line).text, QString("The judge calls for order."));
    QVERIFY(l_rig.heard(1).isEmpty());
    QVERIFY(l_rig.player().last_message.isEmpty());
    QVERIFY(l_rig.player().iniswap.isEmpty());
    QVERIFY(l_rig.player().showname().isEmpty());
    QCOMPARE(l_rig.player().pairing_with, -1);
    QVERIFY(l_rig.area().lastIcMessage().isEmpty());
}

void tst_IcChat::partnersHaveToChooseEachOther()
{
    Rig l_rig;
    IcLine l_anna = l_rig.line("one");
    l_anna.pair_requested = 1;
    l_anna.pair_front_back = "^1";
    l_anna.self_offset = "5&10";
    QVERIFY(l_rig.say(l_anna).is_done);
    ao2::IcToClient l_heard = l_rig.heard(1).value(0);
    QCOMPARE(l_heard.other_char_id, -1);
    QCOMPARE(l_heard.other_name, QString("0"));

    IcLine l_bob = l_rig.line("two", 1);
    l_bob.pair_requested = 0;
    l_bob.pair_front_back = "^0";
    QVERIFY(l_rig.say(l_bob, 1).is_done);
    l_heard = l_rig.heard(0).value(1);
    QCOMPARE(l_heard.other_char_id, 0);
    QCOMPARE(l_heard.other_name, QString("Phoenix"));
    QCOMPARE(l_heard.other_emote, QString("normal"));
    QCOMPARE(l_heard.other_offset, QString("5&10"));

    // It counts where they stand after this message.
    l_bob = l_rig.line("three", 1);
    l_bob.pair_requested = 0;
    l_bob.side = "wit";
    l_rig.say(l_bob, 1);
    QCOMPARE(l_rig.heard(0).value(0).other_char_id, -1);
}

void tst_IcChat::looksGoToWhoAskedForThem()
{
    Rig l_rig;
    l_rig.clients[1]->person().wants_message_extras = true;
    IcLine l_anna = l_rig.line("one");
    l_anna.pair_requested = 1;
    l_anna.look = "tint=ff8800";
    l_anna.text_effects = "0.3.shake";
    QVERIFY(l_rig.say(l_anna).is_done);
    QCOMPARE(l_rig.heardExtras(1), QString("tint=ff8800|0.3.shake|"));
    for (const akashi::Packet &l_packet : std::as_const(l_rig.connections[0]->written)) {
        QVERIFY(l_packet.header() != "MEX");
    }

    // The partner stands there with the look of their last message.
    IcLine l_bob = l_rig.line("two", 1);
    l_bob.pair_requested = 0;
    QVERIFY(l_rig.say(l_bob, 1).is_done);
    QCOMPARE(l_rig.heardExtras(1), QString("||tint=ff8800"));

    // A refused message changes nothing.
    l_anna.look = "glow";
    l_anna.evidence = 9;
    l_anna.message_text = "three";
    QVERIFY(!l_rig.say(l_anna).is_done);
    QCOMPARE(l_rig.player(0).look, QString("tint=ff8800"));

    // Without a look there is nothing to send.
    QVERIFY(l_rig.say("four").is_done);
    QCOMPARE(l_rig.heard(1).size(), 1);
    QVERIFY(l_rig.say(l_rig.line("five", 1), 1).is_done);
    QCOMPARE(l_rig.heardExtras(1), QString());
}

void tst_IcChat::aChangedMessageLosesItsExtras()
{
    Rig l_rig;
    l_rig.clients[1]->person().wants_message_extras = true;
    IcLine l_line = l_rig.line(" one ");
    l_line.look = "glow";
    l_line.text_effects = "0.3.shake";
    QVERIFY(l_rig.say(l_line).is_done);
    QCOMPARE(l_rig.heardExtras(1), QString("glow|0.3.shake|"));
    // The space in front of the next part is from the server.
    l_line.message_text = "two";
    l_line.has_effect_data = true;
    l_line.additive = 1;
    QVERIFY(l_rig.say(l_line).is_done);
    QCOMPARE(l_rig.heardExtras(1), QString("glow|0.3.shake|"));

    // The places in another text would be wrong.
    l_rig.actions.addView("say_ic", 0, [](const ActionInfo &, int, QVariantMap &f_values) { f_values["message"] = "other"; return true; }, "text");
    l_line.message_text = "three";
    QVERIFY(l_rig.say(l_line).is_done);
    QCOMPARE(l_rig.heardExtras(1), QString("glow||"));
    l_rig.actions.unregisterAll("text");

    // Who hides behind another character is not given away.
    l_rig.actions.addView("say_ic", 0, [](const ActionInfo &, int, QVariantMap &f_values) { f_values["char_name"] = "Judge"; return true; }, "hide");
    l_line.message_text = "four";
    QVERIFY(l_rig.say(l_line).is_done);
    QCOMPARE(l_rig.heardExtras(1), QString("|0.3.shake|"));
    l_rig.actions.unregisterAll("hide");
    l_rig.actions.addChange("say_ic", 0, [](const ActionInfo &, QVariantMap &f_values) { f_values["char_name"] = "Judge"; }, "hide");
    l_line.message_text = "five";
    QVERIFY(l_rig.say(l_line).is_done);
    QCOMPARE(l_rig.heardExtras(1), QString("|0.3.shake|"));
    QVERIFY(l_rig.player(0).look.isEmpty()); // or the partner's next message would tell
    l_rig.actions.unregisterAll("hide");

    // A statement of the testimony is shown without them.
    l_rig.clients[0]->person().wants_message_extras = true;
    l_rig.area().testimonyRecorder()->setState(akashi::TestimonyRecorder::State::Recording);
    l_line.message_text = "Title";
    QVERIFY(l_rig.say(l_line).is_done);
    QCOMPARE(l_rig.heardExtras(1), QString("glow||"));
    l_line.message_text = "Statement";
    QVERIFY(l_rig.say(l_line).is_done);
    QCOMPARE(l_rig.heardExtras(1), QString("glow|0.3.shake|"));
    l_rig.area().testimonyRecorder()->setState(akashi::TestimonyRecorder::State::Playback);
    l_line.additive = 0;
    l_line.message_text = "=";
    QVERIFY(l_rig.say(l_line).is_done);
    QCOMPARE(l_rig.heardExtras(1), QString());
}

void tst_IcChat::onlyTheLastSpeakerGoesOn()
{
    Rig l_rig;
    IcLine l_line = l_rig.line("and then");
    l_line.has_effect_data = true;
    l_line.additive = 1;
    l_rig.say(l_line);
    QCOMPARE(l_rig.heard(1).value(0).additive, 0);
    l_line.message_text = "more";
    l_rig.say(l_line);
    ao2::IcToClient l_heard = l_rig.heard(1).value(0);
    QCOMPARE(l_heard.additive, 1);
    QCOMPARE(l_heard.message_text, QString(" more"));
    l_rig.say("stop", 1);
    l_line.message_text = "again";
    l_rig.say(l_line);
    l_heard = l_rig.heard(1).value(1);
    QCOMPARE(l_heard.additive, 0);
    QCOMPARE(l_heard.message_text, QString("again"));
}

void tst_IcChat::evidenceCanBeRefused()
{
    Rig l_rig;
    QList<int> l_events;
    QVERIFY(l_rig.actions.addDone("present_evidence", 0, [&](const ActionInfo &f_info) { l_events.append(f_info.values["index"].toInt()); }, "test"));
    l_rig.area().appendEvidence({"Knife", "sharp", "k.png"});
    l_rig.say("nothing");
    IcLine l_line = l_rig.line("this");
    l_line.evidence = 1;
    QVERIFY(l_rig.say(l_line).is_done);
    QCOMPARE(l_rig.heard(1).value(1).evidence, 1);
    QCOMPARE(l_events, QList<int>({1}));

    l_rig.heard(0);
    l_rig.addRule("present_evidence", "Not now.");
    l_line.message_text = "and this";
    QVERIFY(l_rig.say(l_line).is_done);
    QCOMPARE(l_rig.notices(0), QString("Not now."));
    QVERIFY(l_rig.notices(1).isEmpty());
    QCOMPARE(l_rig.heard(1).value(0).evidence, 0);
    QCOMPARE(l_events.size(), 1);
}

void tst_IcChat::hiddenEvidenceIsRevealed()
{
    Rig l_rig;
    l_rig.area().setEvidenceAccess(akashi::EvidenceStore::Access::HiddenCm);
    l_rig.area().appendEvidence({"Secret", "<owner=pro>\nno", "a.png"});
    l_rig.area().appendEvidence({"Knife", "<owner=def>\nsharp", "k.png"});
    l_rig.player(0).pos = "def";
    l_rig.player(1).pos = "pro";
    IcLine l_line = l_rig.line("this");
    l_line.evidence = 1; // the first that Anna sees
    QVERIFY(l_rig.say(l_line).is_done);
    QCOMPARE(l_rig.connections[1]->written.first().header(), QString("LE"));
    QCOMPARE(l_rig.heard(0).value(0).evidence, 1);
    QCOMPARE(l_rig.heard(1).value(0).evidence, 2);
}

void tst_IcChat::testimonyIsRecordedAndReplayed()
{
    using State = akashi::TestimonyRecorder::State;
    Rig l_rig;
    akashi::TestimonyRecorder &l_recorder = *l_rig.area().testimonyRecorder();
    l_recorder.setState(State::Recording);
    l_rig.say("Title");
    ao2::IcToClient l_heard = l_rig.heard(1).value(0);
    QCOMPARE(l_heard.message_text, QString("~~-- Title --"));
    QCOMPARE(l_heard.text_color, 3);
    IcLine l_line = l_rig.line("One");
    l_line.side = "wit";
    l_line.text_color = 2;
    l_rig.say(l_line);
    QCOMPARE(l_rig.heard(1).value(0).text_color, 2);
    l_rig.say("Two");
    l_rig.say("a > b");
    QCOMPARE(l_recorder.statementCount(), 3);
    QVERIFY(l_rig.notices(0).contains("Unable to add statements"));

    l_recorder.restart();
    l_rig.heard(0);
    l_rig.heard(1);
    QStringList l_events;
    l_rig.actions.addDone("say_ic", 0, [&](const ActionInfo &f_info) { l_events << f_info.values["message"].toString(); }, "test");
    l_rig.say(">", 1);
    QCOMPARE(l_rig.notices(0), QString("Bob moved to the next statement."));
    l_heard = l_rig.heard(0).value(0);
    QCOMPARE(l_heard.message_text, QString("One"));
    QCOMPARE(l_heard.char_id, -1); // it belongs to nobody
    QCOMPARE(l_heard.text_color, 1);
    QCOMPARE(l_rig.player(1).pos, QString("wit"));
    l_rig.say(">2", 1);
    l_rig.say(">", 1);
    QCOMPARE(l_rig.heardText(0), QString("Two|One"));
    // What was said is the command, not the statement.
    QCOMPARE(l_events, QStringList({">", ">2", ">"}));

    l_recorder.setState(State::Update);
    l_rig.say("New one");
    QCOMPARE(l_rig.heard(1).last().text_color, 1);
    l_recorder.setState(State::Add);
    l_rig.say("Between");
    QCOMPARE(l_recorder.statementCount(), 4);
    l_rig.say(">2", 1);
    l_rig.say("<", 1);
    QCOMPARE(l_rig.heardText(0).section('|', -2), QString("Between|New one"));
}

void tst_IcChat::aFailureAlsoTakesBackTheTestimony()
{
    Rig l_rig;
    akashi::TestimonyRecorder &l_recorder = *l_rig.area().testimonyRecorder();
    l_recorder.setState(akashi::TestimonyRecorder::State::Recording);
    QVERIFY(l_rig.say("Title").is_done);
    l_rig.heard(1);
    l_rig.actions.addView("say_ic", 0, [](const ActionInfo &, int f_client, QVariantMap &f_values) { if (f_client == 1) { f_values["nonsense"] = 1; } return true; }, "test");
    IcLine l_line = l_rig.line("One");
    l_line.showname = "Somebody";
    QVERIFY(!l_rig.say(l_line).is_done);
    QCOMPARE(l_recorder.statementCount(), 1);
    QVERIFY(l_rig.heard(1).isEmpty());
    QCOMPARE(l_rig.player().last_message, QString("Title"));
    QCOMPARE(l_rig.player().showname(), QString("Anna"));
}

void tst_IcChat::pluginsCanSpeakAndChangeWhatIsSaid()
{
    Rig l_rig;
    QVERIFY(l_rig.actions.perform(akashi::Actor::server("Bot"), 0, "say_ic", {{"message", "I am a bot"}, {"char_name", "Judge"}, {"showname", "Bot"}}).is_done);
    ao2::IcToClient l_heard = l_rig.heard(1).value(0);
    QCOMPARE(l_heard.message_text, QString("I am a bot"));
    QCOMPARE(l_heard.char_id, -1);
    QCOMPARE(l_heard.showname, QString("Bot"));
    // A mistake of a plugin is told.
    QVERIFY(!l_rig.actions.perform(akashi::Actor::server("Bot"), 0, "say_ic", {{"message", "hey"}, {"char_name", "Judge"}, {"text_color", 99}}).text.isEmpty());

    // For a player it fills in how they look.
    l_rig.say("hello");
    l_rig.heard(1);
    QCoreApplication::processEvents();
    QVERIFY(l_rig.actions.perform(l_rig.clients[0]->identity().actor(), 0, "say_ic", {{"message", "by command"}}).is_done);
    l_heard = l_rig.heard(1).value(0);
    QCOMPARE(l_heard.char_name, QString("Phoenix"));
    QCOMPARE(l_heard.emote, QString("normal"));
    QCOMPARE(l_heard.side, QString("def"));
    QCOMPARE(l_heard.showname, QString("Anna"));
    QVERIFY(!l_rig.chat.say(l_rig.clients[0]->identity().actor(), 1, l_rig.line("far away")).is_done);

    l_rig.actions.addChange("say_ic", 0, [](const ActionInfo &, QVariantMap &f_values) { f_values["text_color"] = 4; }, "test");
    l_rig.actions.addView("say_ic", 0, [](const ActionInfo &, int f_client, QVariantMap &f_values) { f_values["message"] = "for " + QString::number(f_client); return f_client != 1; }, "test");
    QVERIFY(l_rig.say("to all").is_done);
    QVERIFY(l_rig.heard(1).isEmpty());
    l_heard = l_rig.heard(0).last();
    QCOMPARE(l_heard.message_text, QString("for 0"));
    QCOMPARE(l_heard.text_color, 4);
}

} // namespace unittests
} // namespace tests

QTEST_GUILESS_MAIN(tests::unittests::tst_IcChat)

#include "tst_ic_chat.moc"
