// AI-generated: written by Claude.
#include "packets/area_music.h"
#include "packets/packet_registry.h"
#include "testtools/fake_packet_context.h"

#include <QTest>

namespace tests {
namespace unittests {

using namespace akashi;

class tst_AreaMusic : public QObject
{
    Q_OBJECT

  private Q_SLOTS:
    void initTestCase();

    void musicChangeCallsTheVerb();
    void unknownArgumentMovesToTheNamedArea();
    void judgeControlsReachTheAction();
    void evidenceReachesTheAction();

  private:
    void run(const Packet &f_packet, FakeContext &f_context);

    PacketRegistry m_handlers;
};

void tst_AreaMusic::initTestCase()
{
    registerAreaMusicPackets(m_handlers);
}

void tst_AreaMusic::run(const Packet &f_packet, FakeContext &f_context)
{
    const auto l_spec = m_handlers.spec(f_packet.header());
    QVERIFY(l_spec.has_value());
    m_handlers.handler(f_packet.header())->handle(f_packet, f_context);
}

void tst_AreaMusic::musicChangeCallsTheVerb()
{
    // The verb receives the raw list argument, the client's claimed
    // character id, and a defaulted effects field.
    FakeContext l_context;
    run(Packet("MC", {"song1.opus", "2"}), l_context);
    QCOMPARE(l_context.calls, QStringList({"pickSong:song1.opus|0"}));

    // The effects field passes through when the client sends one.
    FakeContext l_effects;
    run(Packet("MC", {"song1.opus", "2", "", "5"}), l_effects);
    QCOMPARE(l_effects.calls, QStringList({"pickSong:song1.opus|5"}));

    // A category pick reaches the verb unnormalized; stopping the music
    // is the verb's job now.
    FakeContext l_category;
    l_category.music_name_list << "== Music ==";
    run(Packet("MC", {"== Music ==", "0"}), l_category);
    QCOMPARE(l_category.calls, QStringList({"pickSong:== Music ==|0"}));
}

void tst_AreaMusic::unknownArgumentMovesToTheNamedArea()
{
    FakeContext l_context;
    run(Packet("MC", {"Courtroom", "0"}), l_context);
    QCOMPARE(l_context.changed_area, 1);

    // No area of that name either; nothing happens - no move, no verb,
    // no message back.
    FakeContext l_nowhere;
    run(Packet("MC", {"The Moon", "0"}), l_nowhere);
    QVERIFY(l_nowhere.calls.isEmpty());
    QCOMPARE(l_nowhere.changed_area, -100);
}

void tst_AreaMusic::judgeControlsReachTheAction()
{
    // Who may use them is tested with JudgeControls.
    FakeContext l_context;
    run(Packet("RT", {"testimony1"}), l_context);
    run(Packet("RT", {"judgeruling", "1"}), l_context);
    run(Packet("HP", {"1", "5"}), l_context);
    run(Packet("HP", {"3", "5"}), l_context);
    QCOMPARE(l_context.calls, QStringList({"showSplash:testimony1|", "showSplash:judgeruling|1", "changePenalty:1|5", "changePenalty:3|5"}));
}

void tst_AreaMusic::evidenceReachesTheAction()
{
    FakeContext l_context;
    run(Packet("PE", {"Knife", "<owner=def>\nA bloody knife.", "knife.png"}), l_context);
    QCOMPARE(l_context.calls, QStringList({"addEvidence:Knife|<owner=def>\nA bloody knife.|knife.png"}));
}

}
}

QTEST_GUILESS_MAIN(tests::unittests::tst_AreaMusic)

#include "tst_area_music.moc"
