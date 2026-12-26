// AI-generated: written by Claude.
#include "akashi/area_rule.h"
#include "core/client_versions.h"
#include "core/server_settings.h"
#include "packet_rig.h"
#include "server_packets/handshake_packets.h"
#include "server_packets/join_packets.h"
#include "settings/config_store.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QTest>

namespace tests {
namespace unittests {

using namespace akashi;

// One connection that has sent nothing yet.
struct Rig : PacketRig
{
    packets::HandshakePackets handshake{settings, characters, world, players, database.bans, authenticators, moderation, pair_groups, log};
    packets::JoinPackets join{settings, characters, world, players, overview, broadcaster, area_updates, player_list, movement, character_actions};

    Rig()
    {
        handshake.registerIn(packets.handlers());
        join.registerIn(packets.handlers());
        connectOne();
    }
};

class tst_Handshake : public QObject
{
    Q_OBJECT

  private Q_SLOTS:
    void helloStoresHwidAndRepliesWithId();
    void helloRefusesEmptyAndDoubleHwid();
    void helloTurnsAwayBannedHardware();
    void helloBringsStoredSanctions();
    void identifyAcceptsAo2AndDescribesServer();
    void identifyRefusesDoubleAndUnparseableVersions();
    void refusedClientsReadTheMessage();
    void clientVersions();
    void webaoEnableIsReplaced();
    void listsAndTheirLengths();
    void joinShowsTheAreaBeforeDone();
    void joinRefusedByServerRule();
    void joinNeedsAHwidAndHappensOnce();
    void packetsOfTheGameNeedPermission();
    void characterSelectFollowsTheOldRules();
    void morePlayersOverOneConnection();
    void keepaliveAnswersWithCheck();
};

void tst_Handshake::helloStoresHwidAndRepliesWithId()
{
    Rig l_rig;
    QString l_known_as;
    connect(&l_rig.person(), &ClientPerson::identityKnown, this, [&] { l_known_as = l_rig.person().hwid; });
    l_rig.send("HI", {"hwid123"});

    QCOMPARE(l_known_as, QString("hwid123"));
    QVERIFY(l_rig.isOpen());
    QCOMPARE(l_rig.got(), QStringList("ID|0|akashi|" + QCoreApplication::applicationVersion()));
    QCOMPARE(l_rig.log.recent("SERVER").last().values.value("hwid"), QString("hwid123"));
}

void tst_Handshake::helloRefusesEmptyAndDoubleHwid()
{
    Rig l_empty;
    l_empty.send("HI", {""});
    QVERIFY(!l_empty.isOpen());
    QCOMPARE(l_empty.got(), QStringList("BD|A protocol error has been encountered. Packet : HI"));

    // The double send is a protocol error, not a silent close.
    Rig l_double;
    l_double.send("HI", {"first"});
    l_double.send("HI", {"second"});
    QVERIFY(!l_double.isOpen());
    QCOMPARE(l_double.person().hwid, QString("first"));
    QCOMPARE(l_double.got().last(), QString("BD|A protocol error has been encountered. Packet : HI"));
}

void tst_Handshake::helloTurnsAwayBannedHardware()
{
    Rig l_rig;
    const auto l_id = l_rig.database.bans.add({.ipid = "somebody", .hdid = "hwid123", .time = QDateTime::currentSecsSinceEpoch(), .reason = "Naughty", .duration = BanInfo::PERMANENT, .moderator = "Judge"});
    QVERIFY(l_id);
    l_rig.send("HI", {"hwid123"});

    QVERIFY(!l_rig.isOpen());
    QCOMPARE(l_rig.got(), QStringList(QString("BD|Reason: Naughty\nBan ID: %1\nUntil: Permanently.").arg(*l_id)));
}

void tst_Handshake::helloBringsStoredSanctions()
{
    Rig l_rig;
    l_rig.moderation.applySanction("another ipid", "hwid123", "muted", "Judge", std::nullopt, {}, nullptr);
    QVERIFY(!l_rig.person().hasSanction("muted"));
    l_rig.send("HI", {"hwid123"});
    QVERIFY(l_rig.person().hasSanction("muted"));
}

void tst_Handshake::identifyAcceptsAo2AndDescribesServer()
{
    Rig l_rig;
    l_rig.settings.asset_url.set("http://attorneyoffline.de/base/");
    l_rig.settings.server_description.set("A court.");
    l_rig.settings.max_players.set(100);
    l_rig.send("ID", {"AO2", "2.10.1"});

    QVERIFY(l_rig.isOpen());
    QVERIFY(l_rig.person().isIdentified());
    QCOMPARE(l_rig.person().software, QString("AO2 2.10.1"));

    const QStringList l_got = l_rig.got();
    QCOMPARE(l_got.size(), 3);
    QCOMPARE(l_got[0], QString("PN|0|100|A court."));
    // The last feature is the login system that AUTH has to name.
    QVERIFY(l_got[1].startsWith("FL|noencryption|"));
    QVERIFY(l_got[1].endsWith("|auth_password"));
    QCOMPARE(l_got[1].count('|'), 27);
    QCOMPARE(l_got[2], QString("ASS|http://attorneyoffline.de/base/"));
}

void tst_Handshake::identifyRefusesDoubleAndUnparseableVersions()
{
    Rig l_double;
    l_double.send("ID", {"AO2", "2.10.1"});
    l_double.send("ID", {"AO2", "2.10.1"});
    QVERIFY(!l_double.isOpen());
    QCOMPARE(l_double.got().last(), QString("BD|A protocol error has been encountered. Packet : ID"));

    // Any release that parses is accepted - a release-1 client (e.g. DRO) too.
    Rig l_dro;
    l_dro.send("ID", {"AO2", "1.7.5"});
    QVERIFY(l_dro.isOpen() && l_dro.person().isIdentified());

    // Only a version field with no parseable X.Y.Z is refused.
    Rig l_garbage;
    l_garbage.send("ID", {"AO2", "banana"});
    QVERIFY(!l_garbage.isOpen() && !l_garbage.person().isIdentified());
    QCOMPARE(l_garbage.got(), QStringList("BD|A protocol error has been encountered. Packet : ID\nVersion not recognised."));
}

void tst_Handshake::refusedClientsReadTheMessage()
{
    const QVariantList l_rules{QVariantMap{{"client", "AO2"}, {"minimum", "2.10"}, {"message", "Please update."}}};
    // Also with a version that makes no sense otherwise.
    for (const QString &l_version : {"2.1.0", "old"}) {
        Rig l_rig;
        l_rig.settings.client_versions.set(l_rules);
        l_rig.send("ID", {"AO2", l_version});
        QVERIFY(!l_rig.isOpen() && !l_rig.person().isIdentified());
        QCOMPARE(l_rig.got(), QStringList("BD|Please update."));
    }

    // Saying nothing is no way around it.
    Rig l_silent;
    l_silent.settings.client_versions.set(l_rules);
    l_silent.send("HI", {"hwid123"});
    l_silent.got();
    l_silent.send("RD");
    QVERIFY(!l_silent.isOpen() && !l_silent.person().isJoined());
    QVERIFY(l_silent.got().first().startsWith("BD|An unknown client cannot"));
}

void tst_Handshake::clientVersions()
{
    using akashi::refuseClient;
    const auto l_read = [](const char *f_json, QString &f_error) {
        return akashi::readClientVersions(QJsonDocument::fromJson(f_json).array().toVariantList(), f_error);
    };
    QString l_error;
    QVERIFY(l_read("[]", l_error)->isEmpty());
    for (const char *l_wrong : {R"(["AO2 2.10"])", R"([{"minimum": "2.10"}])", R"([{"client": "AO2", "allowed": false}])", R"([{"client": "*", "message": "No."}])", R"([{"client": "AO2", "minimum": 2.10}])", R"([{"client": "AO2", "minimum": "new"}])",
                                R"([{"client": "AO2", "minimun": "2.10"}])", R"([{"client": "AO2", "allowed": "no"}])", R"([{"client": "AO2", "minimum": "2.1"}, {"client": "ao2", "minimum": "2.2"}])"}) {
        l_error.clear();
        QVERIFY2(!l_read(l_wrong, l_error) && l_error.contains("client_versions"), l_wrong);
    }

    const auto l_rules = l_read(R"([{"client": "AO2", "minimum": "2.10", "message": "{software} {version} < {minimum}"},
                                    {"client": "webAO", "allowed": false, "message": "No browsers."},
                                    {"client": "Attorney Online", "minimum": "3.0.1"},
                                    {"client": "Any"}])",
                                l_error);
    QVERIFY2(l_rules, qPrintable(l_error));
    QCOMPARE(refuseClient(*l_rules, "AO2", "2.9.9"), QString("AO2 2.9.9 < 2.10"));
    QCOMPARE(refuseClient(*l_rules, "ao2", "2.10.0"), std::nullopt);
    QCOMPARE(refuseClient(*l_rules, "AO2", "2.10.1-beta"), std::nullopt);
    QCOMPARE(refuseClient(*l_rules, "AO2", "10.0.0"), std::nullopt);
    QCOMPARE(refuseClient(*l_rules, "AO2", "{software} 1.0.0"), QString("AO2 {software} 1.0.0 < 2.10"));
    QCOMPARE(refuseClient(*l_rules, "webAO", "99.0.0"), QString("No browsers."));
    QVERIFY(refuseClient(*l_rules, "Attorney Online", "3.0.0")->contains("3.0.1 or newer"));
    QCOMPARE(refuseClient(*l_rules, "Any", "new"), std::nullopt);
    QCOMPARE(refuseClient(*l_rules, "Other", "9.0.0"), QString("Other cannot be used on this server. These clients can: AO2, Attorney Online, Any."));
    QVERIFY(refuseClient(*l_rules, "", "")->startsWith("An unknown client cannot"));
    QCOMPARE(refuseClient({}, "", ""), std::nullopt);

    // The message for everybody else.
    const auto l_message = l_read(R"([{"client": "AO2"}, {"client": "*", "message": "Not with {software}, sorry. Try {clients}."}])", l_error);
    QVERIFY2(l_message, qPrintable(l_error));
    QCOMPARE(refuseClient(*l_message, "Other", "1.0.0"), QString("Not with Other, sorry. Try AO2."));
    QCOMPARE(refuseClient(*l_message, "", ""), QString("Not with An unknown client, sorry. Try AO2."));
    QCOMPARE(refuseClient(*l_message, "AO2", "1.0.0"), std::nullopt);
    const auto l_open = l_read(R"([{"client": "webAO", "allowed": false}, {"client": "*", "allowed": true}])", l_error);
    QVERIFY2(l_open, qPrintable(l_error));
    QVERIFY(refuseClient(*l_open, "webAO", "1.0.0"));
    QCOMPARE(refuseClient(*l_open, "Other", "1.0.0"), std::nullopt);
    QCOMPARE(refuseClient(*l_open, "", ""), std::nullopt);
}

void tst_Handshake::webaoEnableIsReplaced()
{
    // What is in the file, and which clients may join after it.
    const QList<std::pair<QByteArray, QStringList>> l_files{
        {R"({"Options": {"webao_enable": true}})", {"AO2", "webAO", "Other"}},
        {R"({"Options": {"webao_enable": false}})", {"AO2", "Other"}},
        {R"({"Options": {"webao_enable": false, "client_versions": [{"client": "Other"}]}})", {"Other"}},
        {R"({"Options": {"webao_enable": false, "client_versions": [{"client": "webao", "minimum": "2.5"}]}})", {"webAO"}}};
    for (const auto &[l_text, l_allowed] : l_files) {
        QTemporaryDir l_dir;
        QFile l_file(l_dir.filePath("config.json"));
        QVERIFY(l_file.open(QIODevice::WriteOnly));
        l_file.write(l_text);
        l_file.close();
        // The second time from the changed file.
        for (int i = 0; i < 2; ++i) {
            akashi::ConfigStore l_store(l_dir.path());
            ServerSettings l_settings(&l_store);
            QVERIFY(l_settings.declare());
            akashi::convertWebaoEnable(l_store);
            QVERIFY(!l_store.settings("config")->contains("Options/webao_enable"));
            QString l_error;
            const auto l_rules = akashi::readClientVersions(l_settings.client_versions(), l_error);
            QVERIFY2(l_rules, qPrintable(l_error));
            for (const QString &l_client : {"AO2", "webAO", "Other"}) {
                QCOMPARE(!akashi::refuseClient(*l_rules, l_client, "2.5.0"), l_allowed.contains(l_client));
            }
        }
    }
}

void tst_Handshake::listsAndTheirLengths()
{
    Rig l_rig;
    l_rig.send("askchaa");
    l_rig.send("RC");
    l_rig.send("RM");
    // Two areas, a category and two songs.
    QCOMPARE(l_rig.got(), QStringList({"SI|3|0|5", "SC|Phoenix|Edgeworth|Maya", "SM|Basement|Courtroom|== Music ==|song1.opus|song2.opus"}));
}

void tst_Handshake::joinShowsTheAreaBeforeDone()
{
    Rig l_rig;
    const auto l_mark = [&l_rig](const ActionInfo &f_info) { l_rig.person().write(Packet("TOLD", {f_info.action})); };
    l_rig.actions.addDone("join_server", 0, l_mark, "test");
    l_rig.events.addObserver(EnteredAreaEvent::id, 0, l_mark, "test");
    l_rig.send("HI", {"hwid123"});
    l_rig.got();
    l_rig.send("RD");

    QVERIFY(l_rig.isOpen() && l_rig.person().isJoined());
    const QStringList l_got = l_rig.got();
    // The area comes while the client still shows its loading screen.
    const int l_end = int(l_got.indexOf("DONE"));
    QCOMPARE(l_got.first(), QString("CharsCheck|0|0|0"));
    QCOMPARE(l_got.value(l_end - 1), QString("TI|0|3"));
    QStringList l_headers;
    for (const QString &l_packet : l_got.mid(1, l_end - 2)) {
        l_headers.append(l_packet.section('|', 0, 0));
    }
    l_headers.removeDuplicates();
    QCOMPARE(l_headers, QStringList({"LE", "HP", "BN", "TI", "FM", "MC", "FA", "ARUP"}));
    QCOMPARE(l_got.mid(l_end + 1, 2), QStringList({l_rig.fromServer("=== MOTD ===\r\nMOTD is not set.\r\n============="), "TOLD|join_server"}));
    // Then they are in the player list.
    QVERIFY(l_got.mid(l_end).contains("PR|0|0"));
    QVERIFY(l_got.contains("TOLD|entered_area"));
    QCOMPARE(l_rig.world.areaById(0)->identities(), QVector<int>{0});
}

void tst_Handshake::joinRefusedByServerRule()
{
    Rig l_rig;
    const ActionCheck l_rule = [](const ActionInfo &) -> Refusal { return "The whole floor is locked down."; };
    l_rig.world.floorById(0)->rules.append({.action = "join_server", .rule = "test", .settings = {}, .owner_id = "test", .function = l_rule});
    l_rig.send("HI", {"hwid123"});
    l_rig.got();
    l_rig.send("RD");

    // Turned away like a ban: reason shown, never counted as joined.
    QVERIFY(!l_rig.isOpen() && !l_rig.person().isJoined());
    QCOMPARE(l_rig.got(), QStringList("BD|The whole floor is locked down."));
    QVERIFY(l_rig.world.areaById(0)->identities().isEmpty());
}

void tst_Handshake::joinNeedsAHwidAndHappensOnce()
{
    Rig l_early;
    l_early.send("RD");
    QVERIFY(!l_early.isOpen() && !l_early.person().isJoined());
    QVERIFY(l_early.got().isEmpty());

    Rig l_again;
    l_again.send("HI", {"hwid123"});
    l_again.send("RD");
    l_again.got();
    l_again.send("RD");
    QVERIFY(l_again.got().isEmpty());
}

void tst_Handshake::packetsOfTheGameNeedPermission()
{
    Rig l_rig;
    l_rig.refused = {permission::user};
    l_rig.send("CC", {"0", "1", "pass"});
    QVERIFY(l_rig.player().character().isEmpty());
    l_rig.send("CH", {"0"});
    QCOMPARE(l_rig.got(), QStringList("CHECK"));
}

void tst_Handshake::characterSelectFollowsTheOldRules()
{
    Rig l_rig;
    const int l_anna = l_rig.joinOne();
    const int l_bob = l_rig.joinOne();
    l_rig.send("CC", {"0", "1", "pass"}, l_anna);
    QCOMPARE(l_rig.player(l_anna).character(), QString("Edgeworth"));

    // Somebody has it already. The client just stays in its list.
    l_rig.got(l_bob);
    l_rig.send("CC", {"0", "1", "pass"}, l_bob);
    QVERIFY(l_rig.player(l_bob).character().isEmpty());
    QVERIFY(l_rig.got(l_bob).isEmpty());
    QVERIFY(l_rig.isOpen(l_bob));

    // A choice that is no number means spectating.
    l_rig.send("CC", {"0", "what", "pass"}, l_anna);
    QCOMPARE(l_rig.player(l_anna).char_id, -1);
    QVERIFY(l_rig.isOpen(l_anna));

    // Outside of the list.
    l_rig.got(l_anna);
    l_rig.send("CC", {"0", "12", "pass"}, l_anna);
    QVERIFY(!l_rig.isOpen(l_anna));
    QVERIFY(l_rig.got(l_anna).first().startsWith("KK|"));
    l_rig.send("CC", {"0", "-5", "pass"}, l_bob);
    QVERIFY(!l_rig.isOpen(l_bob));
    QCOMPARE(l_rig.player(l_bob).char_id, -1);
}

void tst_Handshake::morePlayersOverOneConnection()
{
    Rig l_rig;
    const int l_anna = l_rig.joinOne();
    l_rig.got(l_anna);
    l_rig.send("AP", {}, l_anna);
    QCOMPARE(l_rig.person(l_anna).identities.size(), 2);
    ClientIdentity *l_second = l_rig.person(l_anna).identities.last();
    QCOMPARE(l_second->id(), 2);
    QCOMPARE(l_rig.players.identityById(2), l_second);
    QCOMPARE(l_rig.person(l_anna).active_identity, &l_rig.player(l_anna));
    QCOMPARE(l_rig.world.areaById(0)->identities(), QVector<int>({1, 2}));

    // The first one stays as long as the connection.
    l_rig.send("RP", {}, l_anna);
    QCOMPARE(l_rig.person(l_anna).identities.size(), 2);
    Packet l_leave("RP");
    l_leave.setPlayer(2);
    l_rig.connections[l_anna]->receive(l_leave);
    QCOMPARE(l_rig.person(l_anna).identities.size(), 1);
    QVERIFY(!l_rig.players.identityById(2));
    QCOMPARE(l_rig.world.areaById(0)->identities(), QVector<int>{1});

    l_rig.settings.multiclient_limit.set(1);
    l_rig.got(l_anna);
    l_rig.send("AP", {}, l_anna);
    QVERIFY(l_rig.got(l_anna).last().contains("as many players here as this server allows"));
    QCOMPARE(l_rig.person(l_anna).identities.size(), 1);
}

void tst_Handshake::keepaliveAnswersWithCheck()
{
    Rig l_rig;
    l_rig.send("CH", {"0"});
    QCOMPARE(l_rig.got(), QStringList("CHECK"));
}

}
}

QTEST_MAIN(tests::unittests::tst_Handshake)

#include "tst_handshake.moc"
