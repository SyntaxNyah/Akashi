// AI-generated: written by Claude.
#include "packet_rig.h"
#include "server_packets/evidence_packets.h"
#include "server_packets/judge_packets.h"
#include "server_packets/music_packets.h"

#include <QTest>

namespace tests {
namespace unittests {

using namespace akashi;

// Anna plays Phoenix. What the actions do has tests of its own; this is about
// what the packets ask of them.
struct Rig : PacketRig
{
    packets::MusicPackets music_packets{music, movement, world};
    packets::JudgePackets judge_packets{judge};
    packets::EvidencePackets evidence_packets{evidence};
    // The values of every action that was asked for, like "song1.opus|0".
    QStringList asked;

    Rig()
    {
        music_packets.registerIn(packets.handlers());
        judge_packets.registerIn(packets.handlers());
        evidence_packets.registerIn(packets.handlers());
        joinOne("Anna");
        player().setCharacter("Phoenix");
        player().char_id = 0;
        player().spectator = false;
    }

    // Notes these values of an action and refuses it.
    void watch(const QString &f_action, const QStringList &f_values)
    {
        const auto l_check = [this, f_values](const ActionInfo &f_info) -> Refusal {
            QStringList l_values;
            for (const QString &l_value : f_values) {
                l_values.append(f_info.original[l_value].toString());
            }
            asked.append(l_values.join('|'));
            return QStringLiteral("Not now.");
        };
        actions.addCheck(f_action, 0, l_check, "test");
    }
};

class tst_AreaMusic : public QObject
{
    Q_OBJECT

  private Q_SLOTS:
    void aSongFromTheListIsPlayed();
    void anAreaFromTheListIsEntered();
    void judgeControlsReachTheAction();
    void evidenceReachesTheAction();
};

void tst_AreaMusic::aSongFromTheListIsPlayed()
{
    Rig l_rig;
    l_rig.watch("play_music", {"song", "effects"});
    l_rig.send("MC", {"song1.opus", "0"});
    l_rig.send("MC", {"song1.opus", "0", "", "5"});
    QCOMPARE(l_rig.asked, QStringList({"song1.opus|0", "song1.opus|5"}));
    QCOMPARE(l_rig.got(), QStringList({l_rig.fromServer("Not now."), l_rig.fromServer("Not now.")}));
}

void tst_AreaMusic::anAreaFromTheListIsEntered()
{
    Rig l_rig;
    l_rig.send("MC", {"Courtroom", "0"});
    QCOMPARE(l_rig.player().areaId(), 1);
    l_rig.got();

    // No area of that name either; nothing happens.
    l_rig.send("MC", {"The Moon", "0"});
    QCOMPARE(l_rig.player().areaId(), 1);
    QVERIFY(l_rig.got().isEmpty());
}

void tst_AreaMusic::judgeControlsReachTheAction()
{
    Rig l_rig;
    l_rig.watch("show_splash", {"splash", "variant"});
    l_rig.watch("change_penalty", {"bar", "value"});
    l_rig.send("RT", {"testimony1"});
    l_rig.send("RT", {"judgeruling", "1"});
    l_rig.send("HP", {"1", "5"});
    QCOMPARE(l_rig.asked, QStringList({"testimony1|", "judgeruling|1", "1|5"}));
    QCOMPARE(l_rig.got().size(), 3);
}

void tst_AreaMusic::evidenceReachesTheAction()
{
    Rig l_rig;
    const Area &l_area = *l_rig.world.areaById(0);
    l_rig.send("PE", {"Knife", "Sharp.", "knife.png"});
    l_rig.send("PE", {"Badge", "Shiny.", "badge.png"});
    QCOMPARE(l_area.evidence().size(), 2);

    // The number counts from 0, and what is no number is not the first one.
    l_rig.send("EE", {"1", "Old badge", "Dull.", "badge.png"});
    QCOMPARE(l_area.evidence()[1].name, QString("Old badge"));
    l_rig.send("EE", {"first", "Fork", "Sharp.", "fork.png"});
    QCOMPARE(l_area.evidence()[0].name, QString("Knife"));
    l_rig.got();
    l_rig.send("DE", {"first"});
    QCOMPARE(l_area.evidence().size(), 2);
    // The client may show the change already, so it gets the list again.
    QVERIFY(l_rig.got().last().startsWith("LE|"));
    l_rig.send("DE", {"0"});
    QCOMPARE(l_area.evidence().size(), 1);
    QCOMPARE(l_area.evidence()[0].name, QString("Old badge"));
}

}
}

QTEST_MAIN(tests::unittests::tst_AreaMusic)

#include "tst_area_music.moc"
