// AI-generated: written by Claude.
#include "core/outbox.h"
#include "packets/packet_interceptors.h"
#include "testtools/fake_connection.h"

#include <QTest>

using akashi::FakeConnection;
using akashi::Outbox;
using akashi::Packet;

class tst_Outbox : public QObject
{
    Q_OBJECT

  private Q_SLOTS:
    void packetsGoOutAtOnce();
    void packetsWaitForTheNextConnection();
    void aClosedConnectionGetsNothing();
    void onlyTheNewestPacketsWait();
    void interceptorsSeeEveryPacketFirst();
};

static Packet say(const QString &f_text) { return Packet("CT", {"server", f_text}); }

static QStringList textsOf(const FakeConnection &f_connection)
{
    QStringList l_texts;
    for (const Packet &l_packet : f_connection.written) {
        l_texts.append(l_packet.field(1));
    }
    return l_texts;
}

void tst_Outbox::packetsGoOutAtOnce()
{
    Outbox l_outbox(1, nullptr);
    FakeConnection l_connection(true);
    QVERIFY(l_outbox.setConnection(&l_connection));

    l_outbox.send(say("hello"));
    QCOMPARE(textsOf(l_connection), QStringList{"hello"});
    QCOMPARE(l_outbox.waitingCount(), 0);

    l_outbox.closeConnection();
    QVERIFY(!l_connection.isOpen());
}

void tst_Outbox::packetsWaitForTheNextConnection()
{
    Outbox l_outbox(1, nullptr);
    FakeConnection l_lost(true);
    l_outbox.setConnection(&l_lost);
    l_lost.close();
    l_outbox.send(say("first"));
    l_outbox.send(say("second"));
    QVERIFY(l_lost.written.isEmpty());
    QCOMPARE(l_outbox.waitingCount(), 2);

    FakeConnection l_next(true);
    QVERIFY(l_outbox.setConnection(&l_next));
    QCOMPARE(textsOf(l_next), QStringList({"first", "second"}));
    QCOMPARE(l_outbox.waitingCount(), 0);
}

void tst_Outbox::aClosedConnectionGetsNothing()
{
    Outbox l_outbox(1, nullptr);
    l_outbox.send(say("first"));

    FakeConnection l_closed(false);
    l_outbox.setConnection(&l_closed);
    QVERIFY(l_closed.written.isEmpty());
    QCOMPARE(l_outbox.waitingCount(), 1);

    FakeConnection l_open(true);
    l_outbox.setConnection(&l_open);
    QCOMPARE(textsOf(l_open), QStringList{"first"});
}

void tst_Outbox::onlyTheNewestPacketsWait()
{
    Outbox l_outbox(1, nullptr);
    for (int i = 0; i < 512; ++i) {
        l_outbox.send(say(QString::number(i)));
    }
    FakeConnection l_first(true);
    QVERIFY(l_outbox.setConnection(&l_first));
    QCOMPARE(l_first.written.size(), 512);

    // One more than fits, so the oldest is gone.
    l_first.close();
    for (int i = 0; i < 513; ++i) {
        l_outbox.send(say(QString::number(i)));
    }
    QCOMPARE(l_outbox.waitingCount(), 512);
    FakeConnection l_second(true);
    QVERIFY(!l_outbox.setConnection(&l_second));
    QCOMPARE(l_second.written.first().field(1), QString("1"));

    // That is only said once.
    FakeConnection l_third(true);
    QVERIFY(l_outbox.setConnection(&l_third));
}

void tst_Outbox::interceptorsSeeEveryPacketFirst()
{
    akashi::PacketInterceptors l_interceptors;
    l_interceptors.registerInterceptor("CT", 0, [](Packet &f_packet, int f_session_id) {
        if (f_packet.field(1) == "secret") {
            return akashi::PacketInterceptors::Verdict::Drop;
        }
        f_packet.setField(1, QString::number(f_session_id));
        return akashi::PacketInterceptors::Verdict::Pass;
    });
    Outbox l_outbox(7, &l_interceptors);
    FakeConnection l_connection(true);
    l_outbox.setConnection(&l_connection);
    l_outbox.send(say("secret"));
    l_outbox.send(say("hello"));
    QCOMPARE(textsOf(l_connection), QStringList{"7"});
}

QTEST_GUILESS_MAIN(tst_Outbox)
#include "tst_outbox.moc"
