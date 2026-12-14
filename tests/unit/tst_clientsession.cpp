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
    void rebindReplacesAndDeletesOldConnection();
    void forwardsConnectionSignals();
    void serverlessSessionForwardsANullPacketWithoutProcessing();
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
    QCOMPARE(l_session.person().outbox.waitingCount(), 0);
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

    const akashi::ClientIdentity *l_second = l_session.addIdentity(9);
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
