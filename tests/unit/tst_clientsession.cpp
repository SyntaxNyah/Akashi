// AI-generated: written by Claude.
#include "core/client_identity.h"
#include "core/client_session.h"
#include "protocol/packet.h"
#include "testtools/fake_connection.h"

#include <QSignalSpy>
#include <QTest>

using akashi::FakeConnection;

class tst_ClientSession : public QObject
{
    Q_OBJECT

  private Q_SLOTS:
    void writesThroughOpenConnection();
    void buffersWhileConnectionIsDown();
    void rebindReplaysPendingInOrder();
    void bufferIsBoundedAndRecordsOverflow();
    void overflowBeginsExactlyBeyondTheLimit();
    void rebindClearsTheOverflowRecordOnce();
    void rebindReplacesAndDeletesOldConnection();
    void rebindToClosedConnectionKeepsThePending();
    void forwardsConnectionSignals();
    void serverlessSessionForwardsANullPacketWithoutProcessing();
    void aSessionCanHaveSeveralIdentities();
    void reportsTimeoutWhenNobodyReconnects();
    void aNewConnectionCancelsTheWait();
};

void tst_ClientSession::writesThroughOpenConnection()
{
    FakeConnection *l_connection = new FakeConnection(true);
    akashi::ClientSession l_session({}, l_connection, 1);

    l_session.write(akashi::Packet("CT", {"server", "hello"}));

    QCOMPARE(l_connection->written.size(), 1);
    QCOMPARE(l_session.pending_packets.size(), 0);
}

void tst_ClientSession::buffersWhileConnectionIsDown()
{
    FakeConnection *l_connection = new FakeConnection(true);
    akashi::ClientSession l_session({}, l_connection, 1);
    l_connection->close();

    l_session.write(akashi::Packet("CT", {"server", "missed you"}));

    QCOMPARE(l_connection->written.size(), 0);
    QCOMPARE(l_session.pending_packets.size(), 1);
}

void tst_ClientSession::rebindReplaysPendingInOrder()
{
    FakeConnection *l_connection = new FakeConnection(true);
    akashi::ClientSession l_session({}, l_connection, 1);
    l_connection->close();

    l_session.write(akashi::Packet("CT", {"server", "first"}));
    l_session.write(akashi::Packet("CT", {"server", "second"}));

    FakeConnection *l_replacement = new FakeConnection(true);
    l_session.setConnection(l_replacement);

    QCOMPARE(l_session.pending_packets.size(), 0);
    QCOMPARE(l_replacement->written.size(), 2);
    QCOMPARE(l_replacement->written[0].fields()[1], QString("first"));
    QCOMPARE(l_replacement->written[1].fields()[1], QString("second"));
}

void tst_ClientSession::bufferIsBoundedAndRecordsOverflow()
{
    FakeConnection *l_connection = new FakeConnection(false);
    akashi::ClientSession l_session({}, l_connection, 1);

    for (int i = 0; i < 600; i++) {
        l_session.write(akashi::Packet("CT", {"server", QString::number(i)}));
    }

    QCOMPARE(l_session.pending_packets.size(), 512);
    QVERIFY(l_session.pending_overflowed);
    // The oldest packets are the dropped ones.
    QCOMPARE(l_session.pending_packets.head().fields()[1], QString::number(600 - 512));
}

void tst_ClientSession::overflowBeginsExactlyBeyondTheLimit()
{
    FakeConnection *l_connection = new FakeConnection(false);
    akashi::ClientSession l_session({}, l_connection, 1);

    // The 512th packet still fits without a drop.
    for (int i = 0; i < 512; i++) {
        l_session.write(akashi::Packet("CT", {"server", QString::number(i)}));
    }
    QCOMPARE(l_session.pending_packets.size(), 512);
    QVERIFY(!l_session.pending_overflowed);
    QCOMPARE(l_session.pending_packets.head().fields()[1], QString("0"));

    // The 513th drops exactly the oldest and records the overflow.
    l_session.write(akashi::Packet("CT", {"server", "512"}));
    QCOMPARE(l_session.pending_packets.size(), 512);
    QVERIFY(l_session.pending_overflowed);
    QCOMPARE(l_session.pending_packets.head().fields()[1], QString("1"));
}

void tst_ClientSession::rebindClearsTheOverflowRecordOnce()
{
    // On a live server the rebind also tells the person about the gap; the
    // record must reset with it, so only the rebind after THIS overflow
    // speaks. A server-less session skips the message but keeps the reset.
    FakeConnection *l_connection = new FakeConnection(false);
    akashi::ClientSession l_session({}, l_connection, 1);

    for (int i = 0; i < 513; i++) {
        l_session.write(akashi::Packet("CT", {"server", QString::number(i)}));
    }
    QVERIFY(l_session.pending_overflowed);

    FakeConnection *l_replacement = new FakeConnection(true);
    l_session.setConnection(l_replacement);
    QCOMPARE(l_replacement->written.size(), 512);
    QVERIFY(!l_session.pending_overflowed);
}

void tst_ClientSession::rebindReplacesAndDeletesOldConnection()
{
    FakeConnection *l_connection = new FakeConnection(true);
    akashi::ClientSession l_session({}, l_connection, 1);
    QSignalSpy l_destroyed(l_connection, &QObject::destroyed);

    FakeConnection *l_replacement = new FakeConnection(true);
    l_session.setConnection(l_replacement);

    QCOMPARE(l_session.connection, l_replacement);
    QCOMPARE(l_replacement->parent(), &l_session);
    // The old connection is deleted through the event loop.
    QTRY_COMPARE(l_destroyed.size(), 1);

    // Signals of a replaced connection no longer reach the session.
    l_session.write(akashi::Packet("CT", {"server", "current connection only"}));
    QCOMPARE(l_replacement->written.size(), 1);
}

void tst_ClientSession::rebindToClosedConnectionKeepsThePending()
{
    FakeConnection *l_connection = new FakeConnection(true);
    akashi::ClientSession l_session({}, l_connection, 1);
    l_connection->close();

    l_session.write(akashi::Packet("CT", {"server", "first"}));
    l_session.write(akashi::Packet("CT", {"server", "second"}));

    // A replacement that is already closed replays nothing and loses nothing.
    FakeConnection *l_closed = new FakeConnection(false);
    l_session.setConnection(l_closed);
    QCOMPARE(l_closed->written.size(), 0);
    QCOMPARE(l_session.pending_packets.size(), 2);

    // The next open connection gets the whole held sequence in order.
    FakeConnection *l_open = new FakeConnection(true);
    l_session.setConnection(l_open);
    QCOMPARE(l_session.pending_packets.size(), 0);
    QCOMPARE(l_open->written.size(), 2);
    QCOMPARE(l_open->written[0].fields()[1], QString("first"));
    QCOMPARE(l_open->written[1].fields()[1], QString("second"));
}

void tst_ClientSession::forwardsConnectionSignals()
{
    FakeConnection *l_connection = new FakeConnection(true);
    akashi::ClientSession l_session({}, l_connection, 1);
    QSignalSpy l_packets(&l_session, &akashi::ClientSession::packetReceived);
    QSignalSpy l_closed(&l_session, &akashi::ClientSession::connectionClosed);

    l_connection->receive(akashi::Packet("CH", {"1"}));
    l_connection->close();
    l_connection->close(); // a second close must not double-report

    QCOMPARE(l_packets.size(), 1);
    QCOMPARE(l_closed.size(), 1);
}

void tst_ClientSession::serverlessSessionForwardsANullPacketWithoutProcessing()
{
    FakeConnection *l_connection = new FakeConnection(true);
    akashi::ClientSession l_session({}, l_connection, 1);
    QSignalSpy l_packets(&l_session, &akashi::ClientSession::packetReceived);

    // Text that cannot be read still arrives, as a null packet: the message
    // limit has to count it.
    Q_EMIT l_connection->textReceived("no ending");
    Q_EMIT l_connection->textReceived("#garbage#%");

    QCOMPARE(l_packets.size(), 2);
    QCOMPARE(l_connection->written.size(), 0);
    QCOMPARE(l_session.pending_packets.size(), 0);
}

void tst_ClientSession::aSessionCanHaveSeveralIdentities()
{
    FakeConnection *l_connection = new FakeConnection(true);
    akashi::ClientSession l_session({}, l_connection, 4);

    // The default character exists, reuses the session id, and is active.
    QCOMPARE(l_session.identities.size(), 1);
    QCOMPARE(l_session.active_identity, l_session.identities.first());
    QCOMPARE(l_session.active_identity->id(), 4);
    QCOMPARE(l_session.active_identity->session(), &l_session);

    const akashi::ClientIdentity *l_second = l_session.addIdentity(9);
    QCOMPARE(l_second->id(), 9);
    QCOMPARE(l_session.identities.size(), 2);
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
    l_session.write(akashi::Packet("CT", {"server", "while you were away"}));
    l_session.waitForReconnect(60);

    FakeConnection *l_replacement = new FakeConnection(true);
    l_session.setConnection(l_replacement);

    // The person is back: the wait ends, no timeout fires, and the packets
    // held while the connection was down arrive on the new one.
    QVERIFY(!l_session.isWaitingForReconnect());
    QVERIFY(!l_session.reconnect_timer->isActive());
    QCOMPARE(l_timed_out.size(), 0);
    QCOMPARE(l_replacement->written.size(), 1);
}

QTEST_MAIN(tst_ClientSession)
#include "tst_clientsession.moc"
