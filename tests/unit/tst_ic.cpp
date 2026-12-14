// AI-generated: written by Claude.
#include "packet_rig.h"
#include "server_packets/ic_packets.h"

#include <QTest>

namespace tests {
namespace unittests {

using namespace akashi;

class tst_Ic : public QObject
{
    Q_OBJECT

  private Q_SLOTS:
    void passesOnWhatThePlayerSays();
};

void tst_Ic::passesOnWhatThePlayerSays()
{
    PacketRig l_rig;
    packets::IcPackets l_packets(l_rig.ic_chat);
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

}
}

QTEST_MAIN(tests::unittests::tst_Ic)

#include "tst_ic.moc"
