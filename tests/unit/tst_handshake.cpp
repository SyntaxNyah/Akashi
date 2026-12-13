// AI-generated: written by Claude.
#include "core/client_versions.h"
#include "core/server_settings.h"
#include "packets/handshake.h"
#include "packets/packet_registry.h"
#include "testtools/fake_packet_context.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QTest>

namespace tests {
namespace unittests {

using namespace akashi;

class tst_Handshake : public QObject
{
    Q_OBJECT

  private Q_SLOTS:
    void initTestCase();

    void helloStoresHwidAndRepliesWithId();
    void helloRefusesEmptyAndDoubleHwid();
    void helloTurnsAwayBannedHardware();
    void identifyAcceptsAo2AndDescribesServer();
    void identifyRefusesDoubleAndUnparseableVersions();
    void refusedClientsReadTheMessage();
    void clientVersions();
    void webaoEnableIsReplaced();
    void resourceCountsMatchTheLists();
    void characterAndMusicListsAreSent();
    void joinRunsJoinRulesBeforeDone();
    void joinRefusedByServerRule();
    void joinNeedsAHwidAndHappensOnce();
    void characterSelectFollowsTheOldRules();
    void keepaliveAnswersWithCheck();
    void characterPasswordIsRemembered();

  private:
    // Runs a packet the way the dispatcher does: resolve, decode, handle.
    void run(const Packet &f_packet, FakeContext &f_context);

    PacketRegistry m_handlers;
};

void tst_Handshake::initTestCase()
{
    registerHandshakePackets(m_handlers);
}

void tst_Handshake::run(const Packet &f_packet, FakeContext &f_context)
{
    const auto l_spec = m_handlers.spec(f_packet.header());
    QVERIFY(l_spec.has_value());
    m_handlers.handler(f_packet.header())->handle(f_packet, f_context);
}

void tst_Handshake::helloStoresHwidAndRepliesWithId()
{
    FakeContext l_context;
    run(Packet("HI", {"hwid123"}), l_context);

    QCOMPARE(l_context.stored_hwid, QString("hwid123"));
    QVERIFY(!l_context.closed);
    // The ban check happens after the attempt is logged.
    QCOMPARE(l_context.calls, QStringList({"setHwid", "logConnectionAttempt", "send:ID"}));
    QCOMPARE(l_context.sent.at(0).field(0), QString("5"));
    QCOMPARE(l_context.sent.at(0).field(1), QString("akashi"));
}

void tst_Handshake::helloRefusesEmptyAndDoubleHwid()
{
    FakeContext l_empty;
    run(Packet("HI", {""}), l_empty);
    QVERIFY(l_empty.closed);
    QCOMPARE(l_empty.sent.at(0).header(), QString("BD"));

    FakeContext l_double;
    l_double.stored_hwid = "already-set";
    run(Packet("HI", {"hwid123"}), l_double);
    QVERIFY(l_double.closed);
    QCOMPARE(l_double.stored_hwid, QString("already-set"));
    // The double send is a protocol error, not a silent close.
    QCOMPARE(l_double.sent.at(0).header(), QString("BD"));
    QCOMPARE(l_double.sent.at(0).field(0), QString("A protocol error has been encountered. Packet : HI"));
}

void tst_Handshake::helloTurnsAwayBannedHardware()
{
    FakeContext l_context;
    l_context.ban = BanRecord{99, "Naughty", QDateTime(), true};
    run(Packet("HI", {"hwid123"}), l_context);

    QVERIFY(l_context.closed);
    const QString l_notice = l_context.sent.at(0).field(0);
    QVERIFY(l_notice.contains("Reason: Naughty"));
    QVERIFY(l_notice.contains("Ban ID: 99"));
    QVERIFY(l_notice.contains("Until: Permanently."));
}

void tst_Handshake::identifyAcceptsAo2AndDescribesServer()
{
    FakeContext l_context;
    run(Packet("ID", {"AO2", "2.10.1"}), l_context);

    QVERIFY(!l_context.closed);
    QVERIFY(l_context.identified);

    // PN with the live player count, the feature list, and the asset link.
    QCOMPARE(l_context.sent.size(), 3);
    QCOMPARE(l_context.sent.at(0).header(), QString("PN"));
    QCOMPARE(l_context.sent.at(0).field(0), QString("3"));
    QCOMPARE(l_context.sent.at(0).field(1), QString("100"));
    QCOMPARE(l_context.sent.at(1).header(), QString("FL"));
    QCOMPARE(l_context.sent.at(1).fieldCount(), 22);
    // The one auth token, built from the context's active system.
    QCOMPARE(l_context.sent.at(1).field(21), QString("auth_password"));
    QCOMPARE(l_context.sent.at(2).header(), QString("ASS"));
    QCOMPARE(l_context.sent.at(2).field(0), QString("http://attorneyoffline.de/base/"));
}

void tst_Handshake::identifyRefusesDoubleAndUnparseableVersions()
{
    FakeContext l_double;
    l_double.identified = true;
    run(Packet("ID", {"AO2", "2.10.1"}), l_double);
    QVERIFY(l_double.closed);
    QCOMPARE(l_double.sent.at(0).header(), QString("BD"));

    // Any release that parses is accepted - a release-1 client (e.g. DRO) too.
    FakeContext l_dro;
    run(Packet("ID", {"AO2", "1.7.5"}), l_dro);
    QVERIFY(!l_dro.closed);
    QVERIFY(l_dro.identified);

    // Only a version field with no parseable X.Y.Z is refused.
    FakeContext l_garbage;
    run(Packet("ID", {"AO2", "banana"}), l_garbage);
    QVERIFY(l_garbage.closed);
    QVERIFY(!l_garbage.identified);
    QCOMPARE(l_garbage.sent.at(0).header(), QString("BD"));
    QCOMPARE(l_garbage.sent.at(0).field(0), QString("A protocol error has been encountered. Packet : ID\nVersion not recognised."));
}

void tst_Handshake::refusedClientsReadTheMessage()
{
    FakeContext l_old;
    l_old.refusal = "Please update.";
    run(Packet("ID", {"AO2", "2.1.0"}), l_old);
    QVERIFY(l_old.closed && !l_old.identified);
    QCOMPARE(l_old.sent, QList<Packet>{Packet("BD", {"Please update."})});

    // Also with a version that makes no sense otherwise.
    FakeContext l_strange;
    l_strange.refusal = "Please update.";
    run(Packet("ID", {"AO2", "old"}), l_strange);
    QCOMPARE(l_strange.sent, QList<Packet>{Packet("BD", {"Please update."})});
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

void tst_Handshake::resourceCountsMatchTheLists()
{
    FakeContext l_context;
    run(Packet("askchaa"), l_context);

    QCOMPARE(l_context.sent.at(0).header(), QString("SI"));
    QCOMPARE(l_context.sent.at(0).field(0), QString("3"));
    QCOMPARE(l_context.sent.at(0).field(1), QString("0"));
    // Two areas plus two songs.
    QCOMPARE(l_context.sent.at(0).field(2), QString("4"));
}

void tst_Handshake::characterAndMusicListsAreSent()
{
    FakeContext l_context;
    run(Packet("RC"), l_context);
    QCOMPARE(l_context.sent.at(0).header(), QString("SC"));
    QCOMPARE(l_context.sent.at(0).fields(), l_context.character_list);

    FakeContext l_music;
    run(Packet("RM"), l_music);
    QCOMPARE(l_music.sent.at(0).header(), QString("SM"));
    QCOMPARE(l_music.sent.at(0).fields(), l_music.area_name_list + l_music.music_name_list);
}

void tst_Handshake::joinRunsJoinRulesBeforeDone()
{
    FakeContext l_context;
    l_context.stored_hwid = "hwid123";

    run(Packet("RD"), l_context);

    QVERIFY(l_context.joined);
    QVERIFY(!l_context.closed);
    // The area's state travels through the player_joined after-rules, which
    // must run while the client still shows its loading screen.
    const QStringList l_expected = {
        "checkBeforeRule:server_joined",
        "markJoined", "announceCharsTaken",
        "runAfterRule:player_joined",
        "send:TI", "send:DONE",
        "message:=== MOTD ===\r\nMOTD is not set.\r\n=============",
        "runAfterRule:server_joined",
        "finishJoin", "broadcastPlayerCount"};
    QCOMPARE(l_context.calls, l_expected);

    // The stopped global timer is the only packet the handler still builds.
    QCOMPARE(l_context.sent.at(0).fields(), QStringList({"0", "3"}));
}

void tst_Handshake::joinRefusedByServerRule()
{
    FakeContext l_context;
    l_context.stored_hwid = "hwid123";
    l_context.before_rule_block = "The whole floor is locked down.";

    run(Packet("RD"), l_context);

    // Turned away like a ban: reason shown, never counted as joined.
    QVERIFY(!l_context.joined);
    QVERIFY(l_context.closed);
    QCOMPARE(l_context.calls, QStringList({"checkBeforeRule:server_joined", "send:BD", "close"}));
    QCOMPARE(l_context.sent.at(0).fields(), QStringList({"The whole floor is locked down."}));
}

void tst_Handshake::joinNeedsAHwidAndHappensOnce()
{
    FakeContext l_early;
    run(Packet("RD"), l_early);
    QVERIFY(l_early.closed);
    QVERIFY(!l_early.joined);
    QVERIFY(l_early.sent.isEmpty());

    FakeContext l_again;
    l_again.stored_hwid = "hwid123";
    l_again.joined = true;
    run(Packet("RD"), l_again);
    QCOMPARE(l_again.calls, QStringList());
}

// Pre-join CC is refused by the spec's user permission at dispatch, so the
// handler itself no longer reads the joined flag.
void tst_Handshake::characterSelectFollowsTheOldRules()
{
    FakeContext l_context;
    run(Packet("CC", {"0", "1", "pass"}), l_context);
    QCOMPARE(l_context.selected_char_id, 1);
    QVERIFY(!l_context.closed);

    // A non-numeric choice means spectating.
    FakeContext l_spectator;
    run(Packet("CC", {"0", "what", "pass"}), l_spectator);
    QCOMPARE(l_spectator.selected_char_id, -1);

    // Out of range closes, but the selection still runs, like it always has.
    FakeContext l_out_of_range;
    run(Packet("CC", {"0", "12", "pass"}), l_out_of_range);
    QVERIFY(l_out_of_range.closed);
    QCOMPARE(l_out_of_range.selected_char_id, 12);
    QCOMPARE(l_out_of_range.sent.at(0).header(), QString("KK"));

    // The hostile below-minus-one path gets the same KK and close; the
    // selection seam still sees the raw id (the verb refuses it inside).
    FakeContext l_negative;
    run(Packet("CC", {"0", "-5", "pass"}), l_negative);
    QVERIFY(l_negative.closed);
    QCOMPARE(l_negative.sent.at(0).header(), QString("KK"));
    QCOMPARE(l_negative.selected_char_id, -5);

    // An in-range pick the verb refuses (a taken character) ends quietly:
    // no KK, no close, no message - the client just keeps its select screen.
    FakeContext l_taken;
    l_taken.select_character_result = false;
    run(Packet("CC", {"0", "1", "pass"}), l_taken);
    QVERIFY(!l_taken.closed);
    QCOMPARE(l_taken.calls, QStringList({"selectCharacter"}));
}

void tst_Handshake::keepaliveAnswersWithCheck()
{
    FakeContext l_context;
    run(Packet("CH", {"0"}), l_context);
    QCOMPARE(l_context.calls, QStringList({"send:CHECK"}));
}

void tst_Handshake::characterPasswordIsRemembered()
{
    FakeContext l_context;
    run(Packet("PW", {"hunter2"}), l_context);
    QCOMPARE(l_context.character_password, QString("hunter2"));
}

}
}

QTEST_GUILESS_MAIN(tests::unittests::tst_Handshake)

#include "tst_handshake.moc"
