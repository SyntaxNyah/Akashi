// AI-generated: written by Claude.
#include "protocol/ao2/casing.h"
#include "protocol/ao2/chat.h"
#include "protocol/ao2/evidence.h"
#include "protocol/ao2/handshake.h"
#include "protocol/ao2/ic.h"
#include "protocol/ao2/judge.h"
#include "protocol/ao2/moderation.h"
#include "protocol/ao2/music.h"
#include "protocol/ao2/players.h"
#include "protocol/ao2_format.h"
#include "protocol/json_format.h"

#include <QTest>

using namespace akashi;

class tst_Protocol : public QObject
{
    Q_OBJECT

  private Q_SLOTS:
    void readsPacketsFromText_data();
    void readsPacketsFromText();
    void countsTextItCannotRead_data();
    void countsTextItCannotRead();
    void writesTheExactText_data();
    void writesTheExactText();
    void everyDefinitionReadsWhatItWrites();
    void shortPacketsReadAsNothing();
    void sameNameTwoDirections();
    void aMissingValueEndsThePacket();
    void evidenceKeepsItsAmpersands();
    void icGroupsAreCompleteOrMissing();
    void jsonIsOnlyAPlace();
};

void tst_Protocol::readsPacketsFromText_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<QString>("header");
    QTest::addColumn<QStringList>("fields");

    QTest::newRow("values") << "CT#Phoenix#Hello#%" << "CT" << QStringList{"Phoenix", "Hello"};
    QTest::newRow("no values") << "askchaa#%" << "askchaa" << QStringList{};
    QTest::newRow("an empty value") << "HI##%" << "HI" << QStringList{""};
    QTest::newRow("empty values at the end") << "SI#110###%" << "SI" << QStringList{"110", "", ""};
    QTest::newRow("escaped song") << "MC#[T<and>T]Objection.opus#0#oldmud0#-1#0#0#%" << "MC"
                                  << QStringList{"[T&T]Objection.opus", "0", "oldmud0", "-1", "0", "0"};
    QTest::newRow("escaped") << "CT#a#<num><percent><dollar><and>#%" << "CT" << QStringList{"a", "#%$&"};
}

void tst_Protocol::readsPacketsFromText()
{
    QFETCH(QString, text);
    QFETCH(QString, header);
    QFETCH(QStringList, fields);
    QCOMPARE(Ao2Format().read(text), QList<Packet>{Packet(header, fields)});
}

void tst_Protocol::countsTextItCannotRead_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<int>("unreadable");
    QTest::addColumn<int>("readable");

    QTest::newRow("nothing") << "" << 1 << 0;
    QTest::newRow("no ending") << "CT#a#b" << 1 << 0;
    QTest::newRow("no name") << "#a#b#%" << 1 << 0;
    QTest::newRow("old encryption") << "#F%D%E#%" << 1 << 0;
    QTest::newRow("a player without a packet") << "@12#%" << 1 << 0;
    QTest::newRow("a player that is no number") << "@a#CH#1#%@#CH#1#%@-1#CH#1#%" << 3 << 0;
    QTest::newRow("a packet of one player") << "@12#CH#1#%" << 0 << 1;
    QTest::newRow("only endings") << "#%#%#%" << 3 << 0;
    QTest::newRow("two packets") << "CH#1#%CH#1#%" << 0 << 2;
    QTest::newRow("a packet and a rest") << "CH#1#%CT#a" << 1 << 1;
    QTest::newRow("a stray % spoils only its own packet") << "CT#a#50%#%CH#1#%" << 1 << 1;
}

void tst_Protocol::countsTextItCannotRead()
{
    QFETCH(QString, text);
    QFETCH(int, unreadable);
    QFETCH(int, readable);
    const QList<Packet> l_packets = Ao2Format().read(text);
    const int l_unreadable = std::count_if(l_packets.begin(), l_packets.end(), [](const Packet &p) { return p.isNull(); });
    QCOMPARE(l_unreadable, unreadable);
    QCOMPARE(l_packets.size() - l_unreadable, readable);
}

void tst_Protocol::writesTheExactText_data()
{
    QTest::addColumn<Packet>("packet");
    QTest::addColumn<QString>("text");

    QTest::newRow("keepalive") << ao2::KeepaliveToClient{}.write() << "CHECK#%";
    QTest::newRow("an empty list") << ao2::EvidenceListToClient{}.write() << "LE#%";
    QTest::newRow("chat") << ao2::ChatToClient{.name = "Server", .message = "50% & more #1", .from_server = true}.write()
                          << "CT#Server#50<percent> <and> more <num>1#1#%";
    QTest::newRow("chat without a colour") << ao2::ChatToClient{.name = "[M]Anna", .message = "hi"}.write() << "CT#[M]Anna#hi#%";
    QTest::newRow("song") << ao2::MusicToClient{.song = "a.opus", .character = 3, .showname = "", .loops = true, .channel = 0, .effects = 1}.write()
                          << "MC#a.opus#3##1#0#1#%";
    QTest::newRow("character") << ao2::CharacterToClient{.player_id = 2, .character = 5}.write() << "PV#2#CID#5#%";
    QTest::newRow("characters in use") << ao2::CharactersTakenToClient{.taken = {true, false}}.write() << "CharsCheck#-1#0#%";
    QTest::newRow("case") << ao2::CaseToClient{.message = "x", .roles = {true, false, true, false, false}}.write() << "CASEA#x#1#0#1#0#0#1#%";
    QTest::newRow("login failed") << ao2::LoginToClient{.result = "0"}.write() << "AUTH#0#%";
    QTest::newRow("timer") << ao2::TimerToClient{.timer = 1, .action = ao2::TIMER_START, .milliseconds = 5000}.write() << "TI#1#0#5000#%";
    QTest::newRow("areas") << ao2::AreaUpdateToClient{.type = 1, .values = {"IDLE", "RP"}}.write() << "ARUP#1#IDLE#RP#%";
    QTest::newRow("a command") << ao2::CommandToServer{.name = "Anna", .command = "pm", .arguments = {"3", "hi & bye"}}.write() << "CMD#Anna#pm#3#hi <and> bye#%";
    QTest::newRow("a new player") << ao2::AddPlayerToClient{.player_id = 12}.write() << "AP#12#%";
    QTest::newRow("no new player") << ao2::AddPlayerToClient{.refusal = "Full."}.write() << "AP#-1#Full.#%";
    Packet l_for_one = ao2::PositionToClient{.position = "wit"}.write();
    l_for_one.setPlayer(12);
    QTest::newRow("for one player") << l_for_one << "@12#SP#wit#%";
    Packet l_empty_for_one = ao2::JoinToClient{}.write();
    l_empty_for_one.setPlayer(0);
    QTest::newRow("for one player, without values") << l_empty_for_one << "@0#DONE#%";
    QTest::newRow("nothing") << Packet() << "";
}

void tst_Protocol::writesTheExactText()
{
    QFETCH(Packet, packet);
    QFETCH(QString, text);
    QCOMPARE(Ao2Format().write(packet), text);
}

// Sends a packet through the text format and reads it on the other side.
template <typename T>
static bool survives(const T &f_packet)
{
    const Packet l_sent = f_packet.write();
    const QList<Packet> l_received = Ao2Format().read(Ao2Format().write(l_sent));
    if (l_received.size() != 1) {
        return false;
    }
    const std::optional<T> l_read = T::read(l_received.first());
    return l_read && l_read->write() == l_sent;
}

void tst_Protocol::everyDefinitionReadsWhatItWrites()
{
    QVERIFY(survives(ao2::DecryptorToClient{}));
    QVERIFY(survives(ao2::HardwareToServer{.hardware_id = "a&b"}));
    QVERIFY(survives(ao2::SoftwareToServer{.name = "AO2", .version = "2.11.0"}));
    QVERIFY(survives(ao2::SoftwareToClient{.player_id = 4, .name = "akashi", .version = "2.1"}));
    QVERIFY(survives(ao2::PlayerCountToClient{.players = 3, .max_players = 100, .description = "#1"}));
    QVERIFY(survives(ao2::PlayerCountToClient{.players = 3, .max_players = 100}));
    QVERIFY(survives(ao2::FeaturesToClient{.names = {"effects", "y_offset"}}));
    QVERIFY(survives(ao2::AssetUrlToClient{.url = "https://example.org/%20"}));
    QVERIFY(survives(ao2::ResourceCountToServer{}));
    QVERIFY(survives(ao2::ResourceCountToClient{.characters = 1, .evidence = 0, .music = 9}));
    QVERIFY(survives(ao2::CharacterListToServer{}));
    QVERIFY(survives(ao2::CharacterListToClient{.names = {"Phoenix", "Edgeworth"}}));
    QVERIFY(survives(ao2::MusicListToServer{}));
    QVERIFY(survives(ao2::MusicListToClient{.entries = {"Lobby", "a.opus"}}));
    QVERIFY(survives(ao2::JoinToServer{}));
    QVERIFY(survives(ao2::JoinToClient{}));
    QVERIFY(survives(ao2::KeepaliveToServer{.character = 2}));
    QVERIFY(survives(ao2::KeepaliveToClient{}));
    QVERIFY(survives(ao2::CharacterToServer{.player_id = 1, .character = 2, .hardware_id = "x"}));
    QVERIFY(survives(ao2::CharacterToClient{.player_id = 1, .character = 2}));
    QVERIFY(survives(ao2::CharactersTakenToClient{.taken = {true, false, true}}));
    QVERIFY(survives(ao2::PlayerListToClient{.player_id = 1, .update = ao2::PLAYER_LIST_REMOVE}));
    QVERIFY(survives(ao2::PlayerDataToClient{.player_id = 1, .type = ao2::PLAYER_DATA_AREA_ID, .value = "3"}));
    QVERIFY(survives(ao2::ChatToServer{.name = "a", .message = "b"}));
    QVERIFY(survives(ao2::ChatToClient{.name = "a", .message = "b", .from_server = false}));
    QVERIFY(survives(ao2::CommandToServer{.name = "a", .command = "pm", .arguments = {"3", "", "b c"}}));
    QVERIFY(survives(ao2::CommandToServer{.name = "a", .command = "help"}));
    QVERIFY(survives(ao2::CommandListToServer{}));
    QVERIFY(survives(ao2::SettingListToServer{}));
    QVERIFY(survives(ao2::SettingListToServer{.page = "plugin/a#b"}));
    QVERIFY(survives(ao2::SettingListToClient{.settings = {"{\"page\":\"area\"}"}}));
    QVERIFY(survives(ao2::SettingListToClient{.page = "server", .settings = {"{\"value\":\"50% & #\"}", "{}"}}));
    QVERIFY(survives(ao2::CommandListToClient{.commands = {"{\"name\":\"50% & #\"}", "{}"}}));
    QVERIFY(survives(ao2::MessageExtrasToServer{}));
    QVERIFY(survives(ao2::MessageExtrasToServer{.look = "tint=ff8800;opacity=80", .text_effects = "0.5.shake"}));
    QVERIFY(survives(ao2::MessageExtrasToClient{.look = "glow", .partner_look = "a#b"}));
    QVERIFY(survives(ao2::AddPlayerToServer{}));
    QVERIFY(survives(ao2::AddPlayerToClient{.player_id = 12}));
    QVERIFY(survives(ao2::AddPlayerToClient{.refusal = "Full."}));
    QVERIFY(survives(ao2::RemovePlayerToServer{}));
    QVERIFY(survives(ao2::NoticeToClient{.message = "line\nline"}));
    QVERIFY(survives(ao2::PositionToClient{.position = "wit"}));
    QVERIFY(survives(ao2::BackgroundToClient{.background = "gs4", .position = ""}));
    QVERIFY(survives(ao2::SubthemeToClient{.name = "a", .reload = true}));
    QVERIFY(survives(ao2::AreaUpdateToClient{.type = 3, .values = {"FREE", "LOCKED"}}));
    QVERIFY(survives(ao2::AreaListToClient{.names = {"Lobby"}}));
    QVERIFY(survives(ao2::MusicToServer{.entry = "a.opus", .character = 1, .showname = "x", .effects = 2}));
    QVERIFY(survives(ao2::MusicToClient{.song = "a.opus", .character = -1, .showname = "", .loops = false, .channel = 1}));
    QVERIFY(survives(ao2::SongListToClient{.songs = {"a", "b"}}));
    QVERIFY(survives(ao2::SplashToServer{.splash = "judgeruling", .variant = "1"}));
    QVERIFY(survives(ao2::SplashToClient{.splash = "testimony1"}));
    QVERIFY(survives(ao2::PenaltyToServer{.bar = 1, .value = 9}));
    QVERIFY(survives(ao2::PenaltyToClient{.bar = 2, .value = 0}));
    QVERIFY(survives(ao2::TimerToClient{.timer = 1, .action = ao2::TIMER_HIDE}));
    QVERIFY(survives(ao2::CasingToServer{.roles = {true, true, false, false, true}}));
    QVERIFY(survives(ao2::CaseToServer{.title = "x", .roles = {true, true, false, false, true}}));
    QVERIFY(survives(ao2::CaseToClient{.message = "x", .roles = {true, true, false, false, true}}));
    QVERIFY(survives(ao2::ModcallToServer{.reason = "x", .player_id = -1}));
    QVERIFY(survives(ao2::ModcallToClient{.message = "x"}));
    QVERIFY(survives(ao2::ModActionToServer{.player_id = 1, .minutes = -1, .reason = "x"}));
    QVERIFY(survives(ao2::LoginToServer{.system = "simple", .values = {"a", "b"}}));
    QVERIFY(survives(ao2::LoginToClient{.result = "challenge", .values = {"a"}}));
    QVERIFY(survives(ao2::DisconnectToClient{.reason = "x"}));
    QVERIFY(survives(ao2::KickToClient{.reason = "x"}));
    QVERIFY(survives(ao2::BanToClient{.reason = "x"}));
    QVERIFY(survives(ao2::EvidenceAddToServer{.evidence = {"a&", "b#", "c.png"}}));
    QVERIFY(survives(ao2::EvidenceEditToServer{.index = 2, .evidence = {"a", "b", "c"}}));
    QVERIFY(survives(ao2::EvidenceDeleteToServer{.index = 2}));
    QVERIFY(survives(ao2::EvidenceListToClient{.evidence = {{"a&b", "50%", "c.png"}, {"", "", ""}}}));
}

void tst_Protocol::shortPacketsReadAsNothing()
{
    QVERIFY(!ao2::HardwareToServer::read(Packet("HI")));
    QVERIFY(!ao2::SoftwareToServer::read(Packet("ID", {"AO2"})));
    QVERIFY(!ao2::MusicToServer::read(Packet("MC", {"a.opus"})));
    QVERIFY(!ao2::EvidenceEditToServer::read(Packet("EE", {"0", "a", "b"})));
    QVERIFY(!ao2::LoginToServer::read(Packet("AUTH", {"simple"})));
    QVERIFY(!ao2::IcToServer::read(Packet("MS", QStringList(14, "0"))));
}

void tst_Protocol::sameNameTwoDirections()
{
    // The fourth value means something else in each direction.
    const Packet l_packet("MC", {"a.opus", "1", "Nick", "1"});
    QCOMPARE(ao2::MusicToServer::read(l_packet)->effects, 1);
    QCOMPARE(ao2::MusicToClient::read(l_packet)->loops, true);
    QVERIFY(!ao2::MusicToClient::read(l_packet)->effects);
}

void tst_Protocol::aMissingValueEndsThePacket()
{
    // Writing the effects without the values before them would shift them.
    ao2::MusicToClient l_music{.song = "a.opus", .character = 1};
    l_music.effects = 4;
    QCOMPARE(l_music.write().fields(), QStringList({"a.opus", "1"}));
}

void tst_Protocol::evidenceKeepsItsAmpersands()
{
    const ao2::EvidenceListToClient l_list{.evidence = {{"Salt & Pepper", "a <and> b", "x.png"}}};
    const QString l_text = Ao2Format().write(l_list.write());
    QCOMPARE(l_text, QString("LE#Salt <and> Pepper&a <and> b&x.png#%"));
    const auto l_read = ao2::EvidenceListToClient::read(Ao2Format().read(l_text).first());
    QCOMPARE(l_read->evidence.first().name, QString("Salt & Pepper"));
    QCOMPARE(l_read->evidence.first().image, QString("x.png"));
}

void tst_Protocol::icGroupsAreCompleteOrMissing()
{
    const QStringList l_base = {"1", "-", "Phoenix", "normal", "Hello", "def", "0", "1", "3", "0", "4&Got it", "0", "0", "0", "2"};

    // 15 values, then 4 about the partner, 7 effects, the blips, the slide.
    const QList<int> l_sizes = {15, 19, 26, 27, 28};
    for (const int l_size : l_sizes) {
        QStringList l_fields = l_base;
        while (l_fields.size() < l_size) {
            l_fields.append(QString::number(l_fields.size()));
        }
        const auto l_message = ao2::IcToServer::read(Packet("MS", l_fields));
        QVERIFY(l_message);
        QCOMPARE(l_message->write().fields(), l_fields);
        QCOMPARE(l_message->has_pair_data, l_size >= 19);
        QCOMPARE(l_message->has_effect_data, l_size >= 26);
        QCOMPARE(l_message->has_blips, l_size >= 27);
        QCOMPARE(l_message->has_slide, l_size >= 28);

        // Values of an incomplete group are left out.
        if (l_size == 19) {
            l_fields << "20" << "21";
            QCOMPARE(ao2::IcToServer::read(Packet("MS", l_fields))->write().fields().size(), 19);
        }
    }

    // The way to the clients has 8 values about the partner.
    QStringList l_fields = l_base;
    l_fields << "Nick" << "4^1" << "Edgeworth" << "thinking" << "5&10" << "3&4" << "1" << "0";
    const auto l_message = ao2::IcToClient::read(Packet("MS", l_fields));
    QCOMPARE(l_message->other_char_id, 4);
    QCOMPARE(l_message->pair_front_back, QString("^1"));
    QCOMPARE(l_message->other_offset, QString("3&4"));
    QCOMPARE(l_message->write().fields(), l_fields);
}

void tst_Protocol::jsonIsOnlyAPlace()
{
    QTest::ignoreMessage(QtWarningMsg, "JSON messages are not supported yet.");
    QCOMPARE(JsonFormat().read("{\"a\":1}"), QList<Packet>{Packet()});
    QTest::ignoreMessage(QtWarningMsg, "JSON messages are not supported yet.");
    QVERIFY(JsonFormat().write(Packet("CT", {"a"})).isEmpty());
}

QTEST_GUILESS_MAIN(tst_Protocol)
#include "tst_protocol_library.moc"
