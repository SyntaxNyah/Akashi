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
    akashi::PairGroups pair_groups{players, settings};
    akashi::IcChatActions chat{actions, players, filters, settings, pair_groups, floodguard};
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
    // The packets of one kind that a player got since the last time.
    QStringList got(int f_client, const QString &f_header)
    {
        QStringList l_packets;
        for (const akashi::Packet &l_packet : std::as_const(connections[f_client]->written)) {
            if (l_packet.header() == f_header) {
                l_packets.append(l_packet.fields().join('|'));
            }
        }
        connections[f_client]->written.clear();
        return l_packets;
    }
    // Anna, Bob and Cleo in one group. Anna is the admin.
    void makeGroup()
    {
        world.areaById(1)->leave(2, 2);
        world.areaById(0)->enter(2, 2);
        player(2).setAreaId(0);
        for (akashi::ClientSession *l_client : std::as_const(clients)) {
            l_client->person().wants_pair_groups = true;
        }
        QVERIFY(pair_groups.invite(player(0), {1, 2}).is_done);
        QVERIFY(pair_groups.accept(player(1)).is_done);
        QVERIFY(pair_groups.accept(player(2)).is_done);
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
    void aGroupIsInvitedAndEnds();
    void onlyTheAdminChangesAGroup();
    void theAdminNamesTheGroup();
    void aGroupIsNamedBeforeTheInvitation();
    void theOthersSeeWhereAMemberStands();
    void groupsCanHaveTheSameName();
    void aGroupIsShownWithTheMessage();
    void othersSeeAnOrdinaryPair();
    void withoutGroupsCharactersArePaired();
    void anOldClientInvitesByCharacter();
    void twoOldClientsChooseEachOther();
    void anOldChoiceDoesNoHarm();
    void ofTwoTheSpeakerSaysWhoIsInFront();
    void commentsComeWhileSomebodySpeaks();
    void onlyTheFocusIsCommentedOn();
    void commentsBeginWithTheLayout();
    void askingAnyMemberAcceptsTheInvitation();
    void invitationsRunOut();
    void whoGoesAwayLeavesTheGroup();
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

void tst_IcChat::aGroupIsInvitedAndEnds()
{
    Rig l_rig;
    l_rig.clients[1]->person().wants_pair_groups = true;
    QVERIFY(!l_rig.pair_groups.accept(l_rig.player(1)).is_done);
    QVERIFY(!l_rig.pair_groups.invite(l_rig.player(0), {0}).is_done);
    QVERIFY(!l_rig.pair_groups.invite(l_rig.player(0), {2}).is_done); // is elsewhere
    QVERIFY(!l_rig.pair_groups.invite(l_rig.player(0), {9}).is_done);
    QVERIFY(!l_rig.pair_groups.invite(l_rig.player(0), {}).is_done);
    QVERIFY(l_rig.pair_groups.invite(l_rig.player(0), {1}).is_done);
    QCOMPARE(l_rig.got(1, "PGI"), QStringList("0|[0] Phoenix|together|1|60|"));
    QVERIFY(!l_rig.pair_groups.invite(l_rig.player(0), {1}).is_done);
    QVERIFY(l_rig.pair_groups.accept(l_rig.player(1)).is_done);
    QCOMPARE(l_rig.got(1, "PG"), QStringList("together|0|0||{\"uid\":0}|{\"uid\":1}"));
    QVERIFY(l_rig.pair_groups.leave(l_rig.player(1)).is_done);
    QCOMPARE(l_rig.got(1, "PG"), QStringList("|-1|-1|"));
    QVERIFY(!l_rig.pair_groups.leave(l_rig.player(0)).is_done);

    // An old client answers in OOC.
    QVERIFY(l_rig.pair_groups.invite(l_rig.player(1), {0}).is_done);
    QVERIFY(l_rig.notices(0).contains("/accept"));
    QVERIFY(l_rig.pair_groups.decline(l_rig.player(0)).is_done);
    QVERIFY(l_rig.got(0, "PGI").isEmpty());

    l_rig.settings.pair_groups.set(false);
    QVERIFY(!l_rig.pair_groups.invite(l_rig.player(0), {1}).is_done);
    QCOMPARE(l_rig.pair_groups.features(), QStringList());
}

void tst_IcChat::onlyTheAdminChangesAGroup()
{
    Rig l_rig;
    l_rig.makeGroup();
    QVERIFY(!l_rig.pair_groups.changeLayout(l_rig.player(1), "wide").is_done);
    QVERIFY(!l_rig.pair_groups.remove(l_rig.player(1), 2).is_done);
    QVERIFY(l_rig.pair_groups.changeLayout(l_rig.player(0), "wide").is_done);

    // What is turned off is not even named.
    QCOMPARE(l_rig.pair_groups.features(), QStringList({"pair_groups", "pair_follow", "pair_wide"}));
    const akashi::Outcome l_outcome = l_rig.pair_groups.changeLayout(l_rig.player(0), "commentary");
    QVERIFY(!l_outcome.is_done && !l_outcome.text.contains("commentary"));

    QVERIFY(l_rig.pair_groups.changeOrder(l_rig.player(0), 2, "front").is_done);
    QVERIFY(l_rig.pair_groups.changeFocus(l_rig.player(0), 1).is_done);
    QCOMPARE(l_rig.got(2, "PG").last(), QString("wide|0|1||{\"uid\":2}|{\"uid\":0}|{\"uid\":1}"));
    // Bob is there the longest.
    QVERIFY(l_rig.pair_groups.leave(l_rig.player(0)).is_done);
    QCOMPARE(l_rig.got(2, "PG").last(), QString("wide|1|1||{\"uid\":2}|{\"uid\":1}"));
}

void tst_IcChat::theAdminNamesTheGroup()
{
    Rig l_rig;
    l_rig.makeGroup();
    QVERIFY(!l_rig.pair_groups.rename(l_rig.player(1), "Defence").is_done);
    QVERIFY(l_rig.pair_groups.rename(l_rig.player(0), "  The \n Defence ").is_done);
    QCOMPARE(l_rig.got(2, "PG").last().section('|', 3, 3), QString("The Defence"));
    QVERIFY(l_rig.pair_groups.describe(l_rig.player(1)).contains("\"The Defence\""));
    QVERIFY(!l_rig.pair_groups.rename(l_rig.player(0), QString(41, 'a')).is_done);
    QCOMPARE(l_rig.got(2, "PG").size(), 0);

    // An invited player reads it too.
    QVERIFY(l_rig.pair_groups.remove(l_rig.player(0), 2).is_done);
    QVERIFY(l_rig.pair_groups.invite(l_rig.player(0), {2}).is_done);
    QCOMPARE(l_rig.got(2, "PGI").last().section('|', 5), QString("The Defence"));
    QVERIFY(l_rig.pair_groups.accept(l_rig.player(2)).is_done);
    QVERIFY(l_rig.pair_groups.rename(l_rig.player(0), "").is_done);
    QCOMPARE(l_rig.got(2, "PG").last().section('|', 3, 3), QString());
}

void tst_IcChat::aGroupIsNamedBeforeTheInvitation()
{
    Rig l_rig;
    l_rig.clients[1]->person().wants_pair_groups = true;
    QVERIFY(l_rig.pair_groups.rename(l_rig.player(0), "Defence").is_done);
    // What was not started does not use it up.
    QVERIFY(!l_rig.pair_groups.invite(l_rig.player(0), {9}).is_done);
    QVERIFY(l_rig.pair_groups.invite(l_rig.player(0), {1}).is_done);
    QCOMPARE(l_rig.got(1, "PGI"), QStringList("0|[0] Phoenix|together|1|60|Defence"));
    QVERIFY(l_rig.pair_groups.accept(l_rig.player(1)).is_done);
    QVERIFY(l_rig.pair_groups.leave(l_rig.player(0)).is_done);

    // It was for that group only.
    QVERIFY(l_rig.pair_groups.invite(l_rig.player(0), {1}).is_done);
    QCOMPARE(l_rig.got(1, "PGI").last().section('|', 5), QString());
}

void tst_IcChat::groupsCanHaveTheSameName()
{
    Rig l_rig;
    l_rig.world.areaById(1)->leave(2, 2);
    l_rig.world.areaById(0)->enter(2, 2);
    l_rig.player(2).setAreaId(0);
    for (const int l_id : {0, 2}) {
        QVERIFY(l_rig.pair_groups.rename(l_rig.player(l_id), "Defence").is_done);
    }
    QVERIFY(l_rig.pair_groups.invite(l_rig.player(0), {1}).is_done);
    QVERIFY(l_rig.pair_groups.accept(l_rig.player(1)).is_done);
    QVERIFY(!l_rig.pair_groups.invite(l_rig.player(2), {1}).is_done);
    QVERIFY(l_rig.pair_groups.describe(l_rig.player(1)).contains("Edgeworth"));
    QVERIFY(l_rig.pair_groups.leave(l_rig.player(1)).is_done);
    QVERIFY(l_rig.pair_groups.invite(l_rig.player(2), {1}).is_done);
    QVERIFY(l_rig.pair_groups.invite(l_rig.player(0), {}).text != QString());
    QVERIFY(l_rig.pair_groups.accept(l_rig.player(1)).is_done);
    const QString l_text = l_rig.pair_groups.describe(l_rig.player(1));
    QVERIFY2(l_text.contains("\"Defence\"") && l_text.contains("[2]") && !l_text.contains("[0]"), qPrintable(l_text));
}

void tst_IcChat::theOthersSeeWhereAMemberStands()
{
    Rig l_rig;
    const auto l_place = [](const QString &f_offset, const QString &f_flip) {
        return *ao2::PairPlaceToServer::read(akashi::Packet("PGP", {f_offset, f_flip}));
    };
    // Alone it tells nobody.
    l_rig.pair_groups.moveTo(l_rig.player(1), l_place("20&-5", "1"));
    QCOMPARE(l_rig.player(1).next_offset, QString());
    l_rig.makeGroup();
    l_rig.say(l_rig.line("one", 1), 1);
    l_rig.got(2, "PG");
    l_rig.pair_groups.moveTo(l_rig.player(1), l_place("20&-500", "1"));
    QCOMPARE(l_rig.got(2, "PG"), QStringList("together|0|0||{\"uid\":0}|{\"flip\":true,\"uid\":1,\"x\":20,\"y\":-100}|{\"uid\":2}"));
    l_rig.pair_groups.moveTo(l_rig.player(1), l_place("20&-100", "1"));
    QVERIFY(l_rig.got(2, "PG").isEmpty());

    // On the stage they are where they last spoke.
    l_rig.got(2, "PGS");
    l_rig.say(l_rig.line("two"));
    const QStringList l_scenes = l_rig.got(2, "PGS");
    QVERIFY(l_scenes.last().contains("\"x\":0,\"y\":0"));
    QVERIFY(!ao2::PairPlaceToServer::read(akashi::Packet("PGP", {})));
}

void tst_IcChat::aGroupIsShownWithTheMessage()
{
    Rig l_rig;
    l_rig.makeGroup();
    IcLine l_bob = l_rig.line("one", 1);
    l_bob.self_offset = "20&-5";
    l_bob.look = "glow";
    l_bob.flip = 1;
    l_bob.side = "pro";
    QVERIFY(l_rig.say(l_bob, 1).is_done);
    // Nobody knows yet how the others look.
    QCOMPARE(l_rig.got(2, "PGS"), QStringList("together|0|1|{\"uid\":1}"));
    QVERIFY(l_rig.say("two").is_done);
    QCOMPARE(l_rig.got(2, "PGS"), QStringList("together|0|0|{\"uid\":0}|{\"emote\":\"normal\",\"flip\":true,\"look\":\"glow\",\"name\":\"Edgeworth\",\"pos\":\"pro\",\"uid\":1,\"x\":20,\"y\":-5}"));

    // It comes right before the message and its extras.
    l_rig.clients[2]->person().wants_message_extras = true;
    l_rig.connections[2]->written.clear();
    IcLine l_anna = l_rig.line("three");
    l_anna.look = "tint=ff8800";
    QVERIFY(l_rig.say(l_anna).is_done);
    QStringList l_headers;
    for (const akashi::Packet &l_packet : std::as_const(l_rig.connections[2]->written)) {
        l_headers.append(l_packet.header());
    }
    QCOMPARE(l_headers, QStringList({"PGS", "MEX", "MS"}));
}

// What an old client sends while somebody is picked as the partner.
static IcLine with(IcLine f_line, int f_partner)
{
    f_line.pair_requested = f_partner;
    return f_line;
}

void tst_IcChat::withoutGroupsCharactersArePaired()
{
    Rig l_rig;
    l_rig.settings.pair_groups.set(false);
    QVERIFY(l_rig.say(with(l_rig.line("one"), 1)).is_done);
    QVERIFY(l_rig.notices(1).isEmpty());
    QVERIFY(l_rig.say(with(l_rig.line("two", 1), 0), 1).is_done);
    QCOMPARE(l_rig.heard(0).last().other_char_id, 0);
    QVERIFY(l_rig.pair_groups.describe(l_rig.player(0)).contains("no pair group"));
}

void tst_IcChat::anOldClientInvitesByCharacter()
{
    Rig l_rig;
    l_rig.clients[1]->person().wants_pair_groups = true;
    l_rig.say(with(l_rig.line("one"), 1));
    QCOMPARE(l_rig.got(1, "PGI"), QStringList("0|[0] Anna|together|1|60|"));
    // The client repeats it with every message.
    l_rig.say(with(l_rig.line("two"), 1));
    QVERIFY(l_rig.got(1, "PGI").isEmpty());
    // Inviting them back is a yes. What a new client says about characters does not count.
    QVERIFY(l_rig.pair_groups.invite(l_rig.player(1), {0}).is_done);
    l_rig.heard(0);
    l_rig.say(with(l_rig.line("three", 1), -1), 1);
    QCOMPARE(l_rig.heard(0).last().other_char_id, 0);

    // Picking nobody ends it.
    l_rig.say(with(l_rig.line("four"), -1));
    QVERIFY(l_rig.pair_groups.describe(l_rig.player(1)).contains("no pair group"));

    // The new client is first. Who has picked them already does not have to answer.
    l_rig.pair_groups.invite(l_rig.player(1), {0});
    QVERIFY(l_rig.notices(0).contains("Choose them"));
    l_rig.say(with(l_rig.line("five"), 1));
    QVERIFY(l_rig.pair_groups.describe(l_rig.player(0)).contains("[1]"));

    // Somebody else instead, who is not here yet.
    l_rig.say(with(l_rig.line("six"), 2));
    QVERIFY(l_rig.pair_groups.describe(l_rig.player(0)).contains("no pair group"));
    l_rig.world.areaById(1)->leave(2, 2);
    l_rig.world.areaById(0)->enter(2, 2);
    l_rig.player(2).setAreaId(0);
    l_rig.say(with(l_rig.line("seven"), 2));
    QVERIFY(l_rig.notices(2).contains("wants to pair"));
}

void tst_IcChat::twoOldClientsChooseEachOther()
{
    Rig l_rig;
    l_rig.say(with(l_rig.line("one"), 1));
    QVERIFY(l_rig.notices(0).contains("You invited"));
    l_rig.say(with(l_rig.line("two", 1), 0), 1);
    QCOMPARE(l_rig.heard(0).last().other_char_id, 0);
    QVERIFY(l_rig.notices(1).contains("You are in a pair group"));

    // One leaves the area and comes back. The other one still wants them.
    l_rig.player(0).pairing_with = -1;
    l_rig.world.areaById(0)->leave(0, 0);
    l_rig.world.areaById(1)->enter(0, 0);
    l_rig.player(0).setAreaId(1);
    QCoreApplication::processEvents();
    QVERIFY(l_rig.pair_groups.describe(l_rig.player(1)).contains("no pair group"));
    l_rig.world.areaById(1)->leave(0, 0);
    l_rig.world.areaById(0)->enter(0, 0);
    l_rig.player(0).setAreaId(0);
    l_rig.heard(1);
    l_rig.say(with(l_rig.line("three"), 1));
    QCOMPARE(l_rig.heard(1).last().other_char_id, 1);
}

void tst_IcChat::anOldChoiceDoesNoHarm()
{
    Rig l_rig;
    l_rig.clients[1]->person().wants_pair_groups = true;
    // After leaving, they are asked again, although their client still names the partner.
    l_rig.say(with(l_rig.line("one"), 1));
    l_rig.pair_groups.accept(l_rig.player(1));
    QVERIFY(l_rig.pair_groups.leave(l_rig.player(0)).is_done);
    l_rig.say(with(l_rig.line("two"), 1));
    QVERIFY(l_rig.pair_groups.describe(l_rig.player(0)).contains("no pair group"));
    QVERIFY(l_rig.pair_groups.invite(l_rig.player(1), {0}).is_done);
    QVERIFY(l_rig.pair_groups.describe(l_rig.player(0)).contains("wants to pair"));
    QVERIFY(l_rig.pair_groups.accept(l_rig.player(0)).is_done);

    // A new character forgets the choice, and the client names it again.
    l_rig.player(0).pairing_with = -1;
    l_rig.say(with(l_rig.line("three"), 1));
    QVERIFY(l_rig.pair_groups.describe(l_rig.player(0)).contains("[1]"));

    // A plugin speaks for them and knows nothing of partners.
    IcLine l_line;
    l_line.message_text = "four";
    QVERIFY(l_rig.say(l_line).is_done);
    QVERIFY(l_rig.pair_groups.describe(l_rig.player(0)).contains("[1]"));
}

void tst_IcChat::ofTwoTheSpeakerSaysWhoIsInFront()
{
    Rig l_rig;
    l_rig.clients[1]->person().wants_pair_groups = true;
    l_rig.say("one");
    l_rig.say("two", 1);
    l_rig.pair_groups.invite(l_rig.player(1), {0});
    l_rig.pair_groups.accept(l_rig.player(0));
    for (const int l_who : {0, 1}) {
        for (const char *l_order : {"^1", "^0"}) {
            IcLine l_line = l_rig.line(QString("%1 %2").arg(l_who).arg(l_order), l_who);
            l_line.pair_front_back = l_order;
            l_rig.got(1, "PGS");
            l_rig.say(l_line, l_who);
            QCOMPARE(l_rig.heard(0).last().pair_front_back, QString(l_order));
            const QStringList l_scene = l_rig.got(1, "PGS").value(0).split('|');
            QCOMPARE(l_scene.value(3) == QString("{\"uid\":%1}").arg(l_who), QString(l_order) == "^0");
        }
    }
    QVERIFY(!l_rig.pair_groups.changeOrder(l_rig.player(1), 0, "front").is_done);
}

void tst_IcChat::othersSeeAnOrdinaryPair()
{
    Rig l_rig;
    l_rig.makeGroup();
    l_rig.clients[2]->person().wants_pair_groups = false;
    IcLine l_bob = l_rig.line("one", 1);
    l_bob.self_offset = "20&-5";
    l_rig.say(l_bob, 1);
    IcLine l_anna = l_rig.line("two");
    l_anna.self_offset = "-30";
    QVERIFY(l_rig.say(l_anna).is_done);
    ao2::IcToClient l_heard = l_rig.heard(2).value(1);
    QCOMPARE(l_heard.other_char_id, 1);
    QCOMPARE(l_heard.other_name, QString("Edgeworth"));
    QCOMPARE(l_heard.other_offset, QString("20&-5"));
    QCOMPARE(l_heard.self_offset, QString("-30"));

    // With the speaker in the middle, the partner keeps the distance.
    l_rig.pair_groups.changeLayout(l_rig.player(0), "follow");
    l_anna.message_text = "three";
    l_rig.say(l_anna);
    l_heard = l_rig.heard(2).value(0);
    QCOMPARE(l_heard.self_offset, QString("0"));
    QCOMPARE(l_heard.other_offset, QString("50&-5"));
    QCOMPARE(l_rig.heard(1).last().self_offset, QString("-30"));

    // On different places there is nobody next to them.
    l_anna.side = "wit";
    for (const char *l_layout : {"together", "follow", "wide"}) {
        l_rig.pair_groups.changeLayout(l_rig.player(0), l_layout);
        l_anna.message_text = l_layout;
        l_rig.say(l_anna);
        QCOMPARE(l_rig.heard(2).value(0).other_char_id, -1);
    }
}

void tst_IcChat::commentsComeWhileSomebodySpeaks()
{
    Rig l_rig;
    l_rig.settings.pair_commentary.set(true);
    l_rig.settings.message_floodguard.set(60000);
    l_rig.makeGroup();
    QVERIFY(l_rig.pair_groups.changeLayout(l_rig.player(0), "commentary").is_done);
    QVERIFY(l_rig.say("main").is_done);
    QVERIFY(!l_rig.say("main again").is_done);
    QCOMPARE(l_rig.heardText(2), QString("main"));

    const QStringList l_last = l_rig.area().lastIcMessage();
    QVERIFY(l_rig.say(l_rig.line(QString(121, 'a'), 1), 1).text.contains("120"));
    QVERIFY(l_rig.say("comment", 1).is_done);
    QCOMPARE(l_rig.heardText(2), QString("comment"));
    QCOMPARE(l_rig.area().lastIcMessage(), l_last);
    QVERIFY(!l_rig.say("too soon", 2).is_done);

    // Turned off again, everybody waits for each other.
    l_rig.settings.pair_commentary.set(false);
    QVERIFY(!l_rig.say("third", 2).is_done);
}

void tst_IcChat::commentsBeginWithTheLayout()
{
    Rig l_rig;
    l_rig.settings.pair_commentary.set(true);
    l_rig.settings.message_floodguard.set(0);
    l_rig.makeGroup();
    l_rig.pair_groups.leave(l_rig.player(2));
    const auto l_changeTo = [&](const QString &f_layout) { return l_rig.pair_groups.changeLayout(l_rig.player(0), f_layout).is_done; };
    const auto l_isComment = [&] { return l_rig.pair_groups.sceneOf(l_rig.player(1))->is_comment; };

    // Nobody has seen Anna yet.
    QVERIFY(l_rig.say("one", 1).is_done);
    QVERIFY(l_changeTo("commentary"));
    QVERIFY(!l_isComment());

    QVERIFY(l_changeTo("together"));
    QVERIFY(l_rig.say("two", 0).is_done);
    QVERIFY(l_rig.say("three", 1).is_done);
    QVERIFY(l_changeTo("commentary"));
    QVERIFY(l_isComment());

    // A stranger keeps the stage.
    QVERIFY(l_changeTo("together"));
    QVERIFY(l_rig.say("four", 2).is_done);
    QVERIFY(l_changeTo("commentary"));
    QVERIFY(!l_isComment());
}

void tst_IcChat::askingAnyMemberAcceptsTheInvitation()
{
    for (const int l_member : {0, 1}) {
        Rig l_rig;
        l_rig.makeGroup();
        l_rig.pair_groups.leave(l_rig.player(2));
        QVERIFY(l_rig.pair_groups.invite(l_rig.player(0), {2}).is_done);
        QVERIFY(l_rig.pair_groups.invite(l_rig.player(2), {l_member}).is_done);
        QVERIFY(!l_rig.pair_groups.accept(l_rig.player(2)).is_done); // is done already
        QVERIFY(l_rig.pair_groups.describe(l_rig.player(2)).contains("[1]"));
    }
}

void tst_IcChat::onlyTheFocusIsCommentedOn()
{
    Rig l_rig;
    l_rig.settings.pair_commentary.set(true);
    l_rig.settings.message_floodguard.set(0);
    l_rig.makeGroup();
    l_rig.pair_groups.leave(l_rig.player(2));
    QVERIFY(l_rig.pair_groups.changeLayout(l_rig.player(0), "commentary").is_done);
    const auto l_isComment = [&] { return l_rig.pair_groups.sceneOf(l_rig.player(1))->is_comment; };
    const auto l_focus = [&] { return l_rig.pair_groups.sceneOf(l_rig.player(1))->packet.focus; };

    // Nobody is on the stage yet.
    QVERIFY(!l_isComment());
    QCOMPARE(l_focus(), 1);
    QVERIFY(l_rig.say("one", 0).is_done);
    QVERIFY(l_isComment());
    QCOMPARE(l_focus(), 0);
    QVERIFY(l_rig.say("two", 1).is_done);
    QVERIFY(l_isComment());
    // Somebody who is not in the group.
    QVERIFY(l_rig.say("three", 2).is_done);
    QVERIFY(!l_isComment());
    QVERIFY(l_rig.say(l_rig.line(QString(121, 'a'), 1), 1).is_done);
    QVERIFY(!l_isComment());
    QVERIFY(l_rig.say("four", 0).is_done);
    QVERIFY(l_isComment());
}

void tst_IcChat::invitationsRunOut()
{
    Rig l_rig;
    l_rig.clients[1]->person().wants_pair_groups = true;
    l_rig.settings.pair_invitation_time.set(1);
    QVERIFY(l_rig.pair_groups.invite(l_rig.player(0), {1}).is_done);
    l_rig.connections[1]->written.clear();
    QTRY_VERIFY(!l_rig.connections[1]->written.isEmpty());
    QCOMPARE(l_rig.got(1, "PGI"), QStringList("-1|||0|0|"));
    QVERIFY(!l_rig.pair_groups.accept(l_rig.player(1)).is_done);
    QVERIFY(l_rig.pair_groups.describe(l_rig.player(0)).contains("no pair group"));
}

void tst_IcChat::whoGoesAwayLeavesTheGroup()
{
    Rig l_rig;
    l_rig.makeGroup();
    l_rig.player(1).setAreaId(1);
    l_rig.player(1).setAreaId(0); // an action that failed
    QCoreApplication::processEvents();
    QVERIFY(l_rig.pair_groups.describe(l_rig.player(0)).contains("Edgeworth"));
    l_rig.player(1).setAreaId(1);
    QCoreApplication::processEvents();
    QVERIFY(!l_rig.pair_groups.describe(l_rig.player(0)).contains("Edgeworth"));

    // Without Cleo there is nobody left, and invitations of a group that is over are over too.
    akashi::ClientSession *l_cleo = l_rig.clients.takeLast();
    l_rig.players.removeClient(2);
    delete l_cleo;
    QVERIFY(l_rig.pair_groups.describe(l_rig.player(0)).contains("no pair group"));
}

} // namespace unittests
} // namespace tests

QTEST_GUILESS_MAIN(tests::unittests::tst_IcChat)

#include "tst_ic_chat.moc"
