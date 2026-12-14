// AI-generated: written by Claude.
#include "core/client_identity.h"
#include "core/client_session.h"
#include "packet_rig.h"
#include "protocol/packet.h"
#include "testtools/fake_connection.h"

#include <QSignalSpy>
#include <QTest>

using akashi::FakeConnection;

class tst_ClientSession : public QObject
{
    Q_OBJECT

  private Q_SLOTS:
    void rebindReplacesAndDeletesOldConnection();
    void reportsTheEndOfTheConnectionOnce();
    void unreadablePacketsCountTowardsTheLimit();
    void aSessionCanHaveSeveralIdentities();
    void reportsTimeoutWhenNobodyReconnects();
    void aNewConnectionCancelsTheWait();
};

void tst_ClientSession::rebindReplacesAndDeletesOldConnection()
{
    FakeConnection *l_connection = new FakeConnection(true);
    akashi::ClientSession l_session({}, l_connection, 1);
    QSignalSpy l_destroyed(l_connection, &QObject::destroyed);

    FakeConnection *l_replacement = new FakeConnection(true);
    l_session.setConnection(l_replacement);

    QCOMPARE(l_replacement->parent(), &l_session);
    // The old connection is deleted through the event loop.
    QTRY_COMPARE(l_destroyed.size(), 1);

    // Signals of a replaced connection no longer reach the session.
    l_session.person().write(akashi::Packet("CT", {"server", "current connection only"}));
    QCOMPARE(l_replacement->written.size(), 1);
}

void tst_ClientSession::reportsTheEndOfTheConnectionOnce()
{
    FakeConnection *l_connection = new FakeConnection(true);
    akashi::ClientSession l_session({}, l_connection, 1);
    QSignalSpy l_closed(&l_session, &akashi::ClientSession::connectionClosed);

    l_connection->close();
    l_connection->close(); // a second close must not double-report

    QCOMPARE(l_closed.size(), 1);
}

void tst_ClientSession::unreadablePacketsCountTowardsTheLimit()
{
    tests::unittests::PacketRig l_rig;
    // High enough that a new second in the middle does not matter.
    l_rig.settings.packet_rate_limit_hard.set(50);
    int l_handled = 0;
    l_rig.packets.handlers().registerHandler({"CH", {}}, [&](const akashi::Packet &, akashi::ClientIdentity &) { ++l_handled; });

    l_rig.connectOne();
    FakeConnection *l_connection = l_rig.connections.first();
    l_connection->receive(akashi::Packet("CH", {"1"}));
    l_connection->receive(akashi::Packet("NOBODY", {"1"}));
    QCOMPARE(l_handled, 1);
    for (int i = 0; i < 100; ++i) {
        Q_EMIT l_connection->textReceived(i % 2 ? "no ending" : "#garbage#%");
    }
    QVERIFY(!l_connection->isOpen());
    QCOMPARE(l_connection->written.last().header(), QString("BD"));

    // Nothing is handled after the end.
    l_connection->receive(akashi::Packet("CH", {"1"}));
    QCOMPARE(l_handled, 1);
}

void tst_ClientSession::aSessionCanHaveSeveralIdentities()
{
    FakeConnection *l_connection = new FakeConnection(true);
    akashi::ClientSession l_session({}, l_connection, 4);

    // The default character exists, reuses the session id, and is active.
    QCOMPARE(l_session.person().identities.size(), 1);
    QCOMPARE(l_session.person().active_identity, l_session.person().identities.first());
    QCOMPARE(l_session.person().active_identity->id(), 4);
    QCOMPARE(&l_session.person().active_identity->person(), &l_session.person());

    const akashi::ClientIdentity *l_second = &l_session.identity().addAnother(9);
    QCOMPARE(l_second->id(), 9);
    QCOMPARE(l_session.person().identities.size(), 2);
}

void tst_ClientSession::reportsTimeoutWhenNobodyReconnects()
{
    FakeConnection *l_connection = new FakeConnection(true);
    akashi::ClientSession l_session({}, l_connection, 1);
    QSignalSpy l_timed_out(&l_session, &akashi::ClientSession::reconnectTimedOut);

    l_connection->lose();
    l_session.waitForReconnect(0);

    QVERIFY(l_session.isWaitingForReconnect());
    QVERIFY(l_timed_out.wait(1000));
}

void tst_ClientSession::aNewConnectionCancelsTheWait()
{
    FakeConnection *l_connection = new FakeConnection(true);
    akashi::ClientSession l_session({}, l_connection, 1);
    QSignalSpy l_timed_out(&l_session, &akashi::ClientSession::reconnectTimedOut);

    l_connection->lose();
    l_session.person().write(akashi::Packet("CT", {"server", "while you were away"}));
    l_session.waitForReconnect(60);

    FakeConnection *l_replacement = new FakeConnection(true);
    l_session.setConnection(l_replacement);

    // The person is back: the wait ends, no timeout fires, and the packets
    // held while the connection was down arrive on the new one.
    QVERIFY(!l_session.isWaitingForReconnect());
    QCOMPARE(l_timed_out.size(), 0);
    QCOMPARE(l_replacement->written.size(), 1);
}

QTEST_MAIN(tst_ClientSession)
#include "tst_clientsession.moc"
