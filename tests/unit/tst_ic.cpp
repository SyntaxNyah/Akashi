// AI-generated: written by Claude.
#include "packet_rig.h"
#include "server_packets/ic_packets.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QTest>

namespace tests {
namespace unittests {

using namespace akashi;

class tst_Ic : public QObject
{
    Q_OBJECT

  private Q_SLOTS:
    void passesOnWhatThePlayerSays();
    void extrasGoWithTheNextMessage();
    void extrasAndTheirMessageCountAsOne();
};

void tst_Ic::passesOnWhatThePlayerSays()
{
    PacketRig l_rig;
    packets::IcPackets l_packets(l_rig.ic_chat, l_rig.pair_groups);
    l_packets.registerIn(l_rig.packets.handlers());
    QStringList l_said;
    const auto l_check = [&l_said](const ActionInfo &f_info) -> Refusal {
        l_said.append(f_info.original["message"].toString());
        return QStringLiteral("Not now.");
    };
    l_rig.actions.addCheck("say_ic", 0, l_check, "test");
    l_rig.joinOne("Nick");
    l_rig.player().setCharacter("Phoenix");
    l_rig.player().char_id = 0;
    l_rig.player().spectator = false;

    QStringList l_fields = {"1", "-", "Phoenix", "normal", "Hello there", "def", "1", "0", "0", "0", "0", "0", "0", "0", "0"};
    l_rig.send("MS", l_fields);
    QCOMPARE(l_said, QStringList("Hello there"));
    QCOMPARE(l_rig.got(), QStringList(l_rig.fromServer("Not now.")));

    // Not as the character of somebody else, and not with half a packet.
    l_fields[8] = "2";
    l_rig.send("MS", l_fields);
    l_rig.send("MS", {"1", "-"});
    QCOMPARE(l_said.size(), 1);
}

// Nick, who speaks, and what clients got of it.
struct Rig : PacketRig
{
    packets::IcPackets ic{ic_chat, pair_groups};

    Rig()
    {
        ic.registerIn(packets.handlers());
        settings.message_floodguard.set(0);
        settings.global_message_floodguard.set(0);
        joinOne("Nick");
        player().setCharacter("Phoenix");
        player().char_id = 0;
        player().spectator = false;
    }
    void say(const QString &f_text) { send("MS", {"1", "-", "Phoenix", "normal", f_text, "def", "1", "0", "0", "0", "0", "0", "0", "0", "0"}); }
    // The extras of what was just said.
    QStringList extras()
    {
        QCoreApplication::processEvents();
        return got().filter("MEX|");
    }
};

void tst_Ic::extrasGoWithTheNextMessage()
{
    Rig l_rig;
    l_rig.send("MEX", {"glow", "0.3.shake"});
    l_rig.say("one");
    QCOMPARE(l_rig.extras(), QStringList());

    // An empty one asks for them, and is not answered.
    l_rig.send("MEX");
    QVERIFY(l_rig.got().isEmpty());
    l_rig.send("MEX", {"glow", "0.3.shake"});
    l_rig.say("two");
    QCOMPARE(l_rig.extras(), QStringList("MEX|glow|0.3.shake|"));
    l_rig.say("three");
    QCOMPARE(l_rig.extras(), QStringList());

    // Anything in between makes them void, also what the server does not know.
    l_rig.send("MEX", {"glow"});
    l_rig.send("XYZ");
    l_rig.say("four");
    QCOMPARE(l_rig.extras(), QStringList());

    l_rig.send("MEX", {QString(501, 'a'), "0.3.shake"});
    l_rig.say("five");
    QCOMPARE(l_rig.extras(), QStringList("MEX||0.3.shake|"));
}

void tst_Ic::extrasAndTheirMessageCountAsOne()
{
    Rig l_rig;
    l_rig.settings.packet_rate_limit_hard.set(4);
    // Not at the end of a second, when the server starts to count anew.
    QTRY_VERIFY(QDateTime::currentMSecsSinceEpoch() % 1000 < 500);
    for (int i = 0; i < 3; ++i) {
        l_rig.send("MEX", {"glow"});
        l_rig.say(QString::number(i));
    }
    QVERIFY(l_rig.isOpen());
    l_rig.say("without");
    QVERIFY(!l_rig.isOpen());
}

}
}

QTEST_MAIN(tests::unittests::tst_Ic)

#include "tst_ic.moc"
