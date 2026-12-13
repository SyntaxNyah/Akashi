// AI-generated: written by Claude.
#include "akashi/command_context.h"
#include "core/client_identity.h"
#include "core/client_session.h"
#include "core/player_directory.h"
#include "plugins/service_registry.h"
#include "testtools/fake_connection.h"

#include <QHostAddress>
#include <QTest>

using akashi::FakeConnection;
using akashi::PlayerDirectory;

namespace tests {
namespace unittests {

class tst_PlayerDirectory : public QObject
{
    Q_OBJECT

  private Q_SLOTS:
    void handsOutLowestIdsFirst();
    void reusesAReturnedIdFirst();
    void lowestModePicksTheLowestFreeId();
    void aFreedIdRestsForAWhile();
    void refusesWhenFull();
    void looksUpClientsNullSafely();
    void removingAClientFreesItsId();
    void listsClientsOldestFirst();
    void resolvesAsAServiceFromTheRegistry();
    void ipKeyGroupsIpv4AndMappedIpv6();
    void countsConnectionsPerIp();
    void everyIdentityHasItsOwnId();

  private:
    akashi::ClientSession *makeClient(int f_id);
    akashi::ClientSession *makeClientWithIp(int f_id, const QString &f_ip);
};

akashi::ClientSession *tst_PlayerDirectory::makeClient(int f_id)
{
    return new akashi::ClientSession({}, new FakeConnection(true), f_id);
}

akashi::ClientSession *tst_PlayerDirectory::makeClientWithIp(int f_id, const QString &f_ip)
{
    auto *l_connection = new FakeConnection(true);
    // The session reads the peer address once at construction.
    l_connection->setPeerAddress(QHostAddress(f_ip));
    return new akashi::ClientSession({}, l_connection, f_id);
}

void tst_PlayerDirectory::handsOutLowestIdsFirst()
{
    PlayerDirectory l_directory;
    l_directory.setCapacity(3);

    QCOMPARE(l_directory.takeId(), 0);
    QCOMPARE(l_directory.takeId(), 1);
    QCOMPARE(l_directory.takeId(), 2);
}

void tst_PlayerDirectory::reusesAReturnedIdFirst()
{
    PlayerDirectory l_directory;
    l_directory.setCapacity(3);
    l_directory.takeId();
    l_directory.takeId();

    l_directory.returnId(0);

    QCOMPARE(l_directory.takeId(), 0);
    QCOMPARE(l_directory.takeId(), 2);
}

void tst_PlayerDirectory::lowestModePicksTheLowestFreeId()
{
    PlayerDirectory l_directory;
    l_directory.setCapacity(4);
    l_directory.takeId();
    l_directory.takeId();
    l_directory.takeId();

    // 1 and 0 come back in that order; last_freed would now hand out 0
    // first, lowest ignores recency and picks the lowest number.
    l_directory.returnId(1);
    l_directory.returnId(0);

    l_directory.setIdAssignment(PlayerDirectory::IdAssignment::Lowest);
    QCOMPARE(l_directory.takeId(), 0);
    QCOMPARE(l_directory.takeId(), 1);
    QCOMPARE(l_directory.takeId(), 3);
    QVERIFY(l_directory.isFull());

    // Switching back keeps working with the same pool.
    l_directory.returnId(2);
    l_directory.returnId(0);
    l_directory.setIdAssignment(PlayerDirectory::IdAssignment::LastFreed);
    QCOMPARE(l_directory.takeId(), 0);
}

void tst_PlayerDirectory::aFreedIdRestsForAWhile()
{
    PlayerDirectory l_directory;
    l_directory.setCapacity(3);
    l_directory.setIdRest(200);
    akashi::ClientSession *l_first = makeClient(l_directory.takeId());
    l_directory.addSession(l_first);

    l_directory.removeSession(0);
    QCOMPARE(l_directory.takeId(), 1);
    QVERIFY(!l_directory.isFull());
    QTest::qWait(300);
    QCOMPARE(l_directory.takeId(), 0);

    // With nothing else left it goes out early.
    l_directory.setCapacity(1);
    akashi::ClientSession *l_second = makeClient(l_directory.takeId());
    l_directory.addSession(l_second);
    l_directory.removeSession(0);
    QVERIFY(!l_directory.isFull());
    QCOMPARE(l_directory.takeId(), 0);
    QCOMPARE(l_directory.takeId(), -1);

    delete l_first;
    delete l_second;
}

void tst_PlayerDirectory::everyIdentityHasItsOwnId()
{
    PlayerDirectory l_directory;
    l_directory.setCapacity(2);
    akashi::ClientSession *l_client = makeClient(l_directory.takeId());
    l_directory.addSession(l_client);
    akashi::ClientIdentity *l_second = l_client->addIdentity(l_directory.takeId());
    l_directory.addIdentity(l_second);

    QVERIFY(l_directory.isFull());
    QCOMPARE(l_directory.clientCount(), 1);
    QCOMPARE(l_directory.identities(), l_client->identities);
    QCOMPARE(l_directory.identityById(1), l_second);
    QCOMPARE(l_directory.sessionById(1), l_client);

    // The person leaves with all of them, whichever number was used.
    l_directory.removeSession(1);
    QVERIFY(!l_directory.sessionById(0));
    QVERIFY(!l_directory.identityById(1));
    QVERIFY(l_directory.identities().isEmpty());
    l_directory.takeId();
    l_directory.takeId();
    QVERIFY(l_directory.isFull());
    delete l_client;
}

void tst_PlayerDirectory::refusesWhenFull()
{
    PlayerDirectory l_directory;
    l_directory.setCapacity(1);

    QVERIFY(!l_directory.isFull());
    QCOMPARE(l_directory.takeId(), 0);
    QVERIFY(l_directory.isFull());
    QCOMPARE(l_directory.takeId(), -1);
}

void tst_PlayerDirectory::looksUpClientsNullSafely()
{
    PlayerDirectory l_directory;
    l_directory.setCapacity(3);
    const int l_id = l_directory.takeId();
    akashi::ClientSession *l_client = makeClient(l_id);
    l_directory.addSession(l_client);

    QCOMPARE(l_directory.sessionById(l_id), l_client);
    // A taken-but-unbound ID, a free ID, and an ID that never existed all
    // give nullptr - never a stale or filler pointer.
    QCOMPARE(l_directory.sessionById(l_directory.takeId()), nullptr);
    QCOMPARE(l_directory.sessionById(2), nullptr);
    QCOMPARE(l_directory.sessionById(999), nullptr);
    QCOMPARE(l_directory.sessionById(-1), nullptr);

    delete l_client;
}

void tst_PlayerDirectory::removingAClientFreesItsId()
{
    PlayerDirectory l_directory;
    l_directory.setCapacity(1);
    const int l_id = l_directory.takeId();
    akashi::ClientSession *l_client = makeClient(l_id);
    l_directory.addSession(l_client);
    QVERIFY(l_directory.isFull());

    l_directory.removeSession(l_id);
    l_directory.removeSession(l_id); // removing twice is ignored

    QCOMPARE(l_directory.sessionById(l_id), nullptr);
    QCOMPARE(l_directory.clientCount(), 0);
    QVERIFY(!l_directory.isFull());
    QCOMPARE(l_directory.takeId(), l_id);

    delete l_client;
}

void tst_PlayerDirectory::listsClientsOldestFirst()
{
    PlayerDirectory l_directory;
    l_directory.setCapacity(3);
    akashi::ClientSession *l_first = makeClient(l_directory.takeId());
    akashi::ClientSession *l_second = makeClient(l_directory.takeId());
    l_directory.addSession(l_first);
    l_directory.addSession(l_second);

    QCOMPARE(l_directory.sessions(), QVector<akashi::ClientSession *>({l_first, l_second}));
    QCOMPARE(l_directory.clientCount(), 2);

    l_directory.clear();
    QCOMPARE(l_directory.clientCount(), 0);

    delete l_first;
    delete l_second;
}

void tst_PlayerDirectory::resolvesAsAServiceFromTheRegistry()
{
    // The directory is a member of the server, so it registers with the
    // non-owning deleter and plugins resolve it as akashi.players.
    PlayerDirectory l_directory;
    l_directory.setCapacity(2);
    akashi::ClientSession *l_client = makeClient(l_directory.takeId());
    l_directory.addSession(l_client);

    akashi::ServiceRegistry l_registry;
    QVERIFY(l_registry.registerService(std::shared_ptr<PlayerDirectory>(&l_directory, [](auto *) {})));

    auto l_resolved = l_registry.resolve<PlayerDirectory>(QStringLiteral("akashi.players"));
    QVERIFY(l_resolved);
    QCOMPARE(l_resolved.get(), &l_directory);
    QCOMPARE(l_resolved->sessions(), QVector<akashi::ClientSession *>({l_client}));
    QVERIFY(l_resolved->serviceVersion().satisfies(QStringLiteral("^1.0.0")));

    // What plugins do with a client that they get from here.
    l_client->setName(QStringLiteral("Phoenix"));
    akashi::TargetPlayer l_player(l_resolved->sessions().constFirst());
    QCOMPARE(l_player.name(), QStringLiteral("Phoenix"));

    delete l_client;
}

void tst_PlayerDirectory::ipKeyGroupsIpv4AndMappedIpv6()
{
    // IPv4 and its IPv4-mapped IPv6 form are the same origin, so they must
    // key identically (the old scan used isEqual's tolerant comparison).
    QCOMPARE(PlayerDirectory::ipKey(QHostAddress(QStringLiteral("1.2.3.4"))),
             PlayerDirectory::ipKey(QHostAddress(QStringLiteral("::ffff:1.2.3.4"))));
    // Different addresses key apart; a real IPv6 keys apart from IPv4.
    QVERIFY(PlayerDirectory::ipKey(QHostAddress(QStringLiteral("1.2.3.4"))) !=
            PlayerDirectory::ipKey(QHostAddress(QStringLiteral("1.2.3.5"))));
    QVERIFY(PlayerDirectory::ipKey(QHostAddress(QStringLiteral("::1"))) !=
            PlayerDirectory::ipKey(QHostAddress(QStringLiteral("1.2.3.4"))));
}

void tst_PlayerDirectory::countsConnectionsPerIp()
{
    PlayerDirectory l_directory;
    l_directory.setCapacity(5);
    akashi::ClientSession *l_a1 = makeClientWithIp(l_directory.takeId(), QStringLiteral("1.2.3.4"));
    akashi::ClientSession *l_a2 = makeClientWithIp(l_directory.takeId(), QStringLiteral("1.2.3.4"));
    akashi::ClientSession *l_b1 = makeClientWithIp(l_directory.takeId(), QStringLiteral("5.6.7.8"));
    l_directory.addSession(l_a1);
    l_directory.addSession(l_a2);
    l_directory.addSession(l_b1);

    const QHostAddress l_a(QStringLiteral("1.2.3.4"));
    const QHostAddress l_b(QStringLiteral("5.6.7.8"));
    QCOMPARE(l_directory.sameIpCount(l_a), 2);
    QCOMPARE(l_directory.sameIpCount(l_b), 1);
    QCOMPARE(l_directory.sameIpCount(QHostAddress(QStringLiteral("9.9.9.9"))), 0);
    // The mapped-IPv6 form of an address sees the same tally.
    QCOMPARE(l_directory.sameIpCount(QHostAddress(QStringLiteral("::ffff:1.2.3.4"))), 2);

    // Removal decrements; the key is dropped when it hits zero.
    l_directory.removeSession(0);
    QCOMPARE(l_directory.sameIpCount(l_a), 1);
    l_directory.removeSession(1);
    QCOMPARE(l_directory.sameIpCount(l_a), 0);
    QCOMPARE(l_directory.sameIpCount(l_b), 1);

    // clear() forgets every tally.
    l_directory.clear();
    QCOMPARE(l_directory.sameIpCount(l_b), 0);

    delete l_a1;
    delete l_a2;
    delete l_b1;
}

}
}

QTEST_GUILESS_MAIN(tests::unittests::tst_PlayerDirectory)

#include "tst_playerdirectory.moc"
