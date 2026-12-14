// AI-generated: written by Claude.
#include "packet_rig.h"
#include "server_packets/modcall_packets.h"
#include "server_packets/moderation_packets.h"

#include <QTest>

namespace tests {
namespace unittests {

using namespace akashi;

// Anna, number 0, and Bob, number 1.
struct Rig : PacketRig
{
    packets::ModcallPackets modcalls{settings, players, log, text_log, events};
    packets::ModerationPackets moderation_packets{settings, players, authenticators, moderation, login};

    Rig()
    {
        modcalls.registerIn(packets.handlers());
        moderation_packets.registerIn(packets.handlers());
        joinOne();
        joinOne("Bob");
        player(0).setCharacter("Phoenix");
    }
};

class tst_Moderation : public QObject
{
    Q_OBJECT

  private Q_SLOTS:
    void modcallAlertsTheModerators();
    void modcallNamesItsTarget();
    void modActionNeedsLoginAndPermission();
    void modActionKicksAndBans();
    void authRoutesArgsToTheActiveSystem();
    void failedLoginsHaveToWait();
    void authRefusesAMismatchedSystemId();
};

void tst_Moderation::modcallAlertsTheModerators()
{
    Rig l_rig;
    ActionInfo l_event;
    l_rig.events.addObserver(ModcallEvent::id, 0, [&](const ActionInfo &f_info) { l_event = f_info; }, "test");
    l_rig.send("ZZ", {"Trouble!", "-1"});
    // No OOC name set, so the character speaks for the caller.
    QCOMPARE(l_rig.got(1), QStringList("ZZ|!!!MODCALL!!!\nArea: Basement\nCaller: [0]Phoenix\nReason: Trouble!"));
    QCOMPARE(l_event.values["reason"].toString(), QString("Trouble!"));
    QCOMPARE(l_event.actor.character, QString("Phoenix"));
    QCOMPARE(l_event.area_id, 0);
    QCOMPARE(l_rig.log.recent("Basement").last().values.value("message"), QString("Trouble!"));

    l_rig.refused = {permission::receive_modcalls};
    l_rig.send("ZZ", {"Trouble!", "-1"});
    QVERIFY(l_rig.got(1).isEmpty());
}

void tst_Moderation::modcallNamesItsTarget()
{
    Rig l_rig;
    l_rig.send("ZZ", {"Spam", "1"});
    QVERIFY(l_rig.got(1).first().contains("Regarding: Bob\n"));
    // An unknown target leaves the notice without a regarding line.
    l_rig.send("ZZ", {"Spam", "9"});
    QVERIFY(!l_rig.got(1).first().contains("Regarding:"));
}

void tst_Moderation::modActionNeedsLoginAndPermission()
{
    Rig l_rig;
    l_rig.send("MA", {"1", "0", "spam"});
    l_rig.person(0).setAuthenticated(true);
    l_rig.refused = {permission::kick};
    l_rig.send("MA", {"1", "0", "spam"});
    l_rig.refused = {permission::ban};
    l_rig.send("MA", {"1", "30", "spam"});
    QCOMPARE(l_rig.got(0), QStringList({l_rig.fromServer("You are not logged in!"), l_rig.fromServer("You do not have permission to kick users."), l_rig.fromServer("You do not have permission to ban users.")}));
    QVERIFY(l_rig.isOpen(1));
}

void tst_Moderation::modActionKicksAndBans()
{
    Rig l_rig;
    l_rig.joinOne("Cleo");
    l_rig.joinOne("Dan");
    l_rig.person(0).setAuthenticated(true);

    l_rig.send("MA", {"1", "0", "spamming"});
    QVERIFY(!l_rig.isOpen(1));
    QCOMPARE(l_rig.got(0), QStringList(l_rig.fromServer("Kicked 1 client(s) with ipid ipid2 for reason: spamming")));
    QVERIFY(l_rig.database.bans.recent().isEmpty());

    l_rig.send("MA", {"2", "30", "spamming"});
    QVERIFY(!l_rig.isOpen(2));
    QCOMPARE(l_rig.got(0), QStringList(l_rig.fromServer("Banned 1 client(s) with ipid ipid3 for reason: spamming (ban 1)")));
    QCOMPARE(l_rig.database.bans.byId(1)->duration, 30 * 60);

    // Anything below 0 is a ban without an end.
    l_rig.send("MA", {"3", "-5", "spamming"});
    QVERIFY(l_rig.database.bans.byId(2)->isPermanent());

    // A missing target only earns a message.
    l_rig.got(0);
    l_rig.send("MA", {"7", "0", "gone"});
    QCOMPARE(l_rig.got(0), QStringList(l_rig.fromServer("User not found.")));
}

void tst_Moderation::authRoutesArgsToTheActiveSystem()
{
    Rig l_rig;
    // Every field after the system id reaches it, in order.
    l_rig.send("AUTH", {"password", "root", "hunter2"});
    QCOMPARE(l_rig.authenticator->asked.last(), QStringList({"root", "hunter2"}));
    QCOMPARE(l_rig.got(0), QStringList("AUTH|0"));
    QVERIFY(!l_rig.person(0).isAuthenticated());

    l_rig.send("AUTH", {"password", "hunter2"});
    QCOMPARE(l_rig.got(0), QStringList("AUTH|1"));
    QVERIFY(l_rig.person(0).isAuthenticated());
    QCOMPARE(l_rig.log.recent("Basement").last().values.value("success"), QString("SUCCESS"));

    l_rig.send("AUTH", {"password", "hunter2"});
    QCOMPARE(l_rig.got(0), QStringList(l_rig.fromServer("You are already logged in!")));
}

void tst_Moderation::failedLoginsHaveToWait()
{
    Rig l_rig;
    for (int i = 0; i < 5; ++i) {
        l_rig.send("AUTH", {"password", "wrong"});
    }
    l_rig.got(0);
    l_rig.send("AUTH", {"password", "hunter2"});
    QVERIFY(l_rig.got(0).first().contains("Too many failed login attempts."));
    QCOMPARE(l_rig.authenticator->asked.size(), 5);
    QVERIFY(!l_rig.person(0).isAuthenticated());
}

void tst_Moderation::authRefusesAMismatchedSystemId()
{
    Rig l_rig;
    l_rig.send("AUTH", {"username", "a", "b"});
    QVERIFY(l_rig.authenticator->asked.isEmpty());
    QCOMPARE(l_rig.got(0), QStringList({"AUTH|0", l_rig.fromServer("This server uses password authentication.")}));
}

}
}

QTEST_MAIN(tests::unittests::tst_Moderation)

#include "tst_moderation.moc"
