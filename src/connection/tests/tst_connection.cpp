// AI-generated: written by Claude.
#include "connection/connection.h"
#include "connection/connector.h"
#include "connection/listener.h"
#include "connection/proxy.h"

#include <QNetworkRequest>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>
#include <QWebSocket>

#include <memory>

using namespace akashi;

// A listener and a connector on this computer, connected to each other.
struct Pair
{
    Listener listener;
    Connector connector;
    std::unique_ptr<Connection> server;
    std::unique_ptr<Connection> client;

    bool open(quint64 f_max_text_size = 0)
    {
        listener.setMaxTextSize(f_max_text_size);
        QObject::connect(&listener, &Listener::connected, &listener, [this](Connection *c) { server.reset(c); });
        QObject::connect(&connector, &Connector::connected, &connector, [this](Connection *c) { client.reset(c); });
        if (!listener.listen(QHostAddress::LocalHost, 0)) {
            return false;
        }
        connector.open(QNetworkRequest(QUrl(QString("ws://127.0.0.1:%1").arg(listener.port()))));
        return QTest::qWaitFor([this] { return server && client; }, 5000);
    }
};

class tst_Connection : public QObject
{
    Q_OBJECT

  private Q_SLOTS:
    void initTestCase() { qRegisterMetaType<akashi::DisconnectKind>(); }
    void textArrivesUnchanged();
    void closingIsCleanOnBothSides_data();
    void closingIsCleanOnBothSides();
    void aDeadConnectionIsLost();
    void aTextThatIsTooLongClosesTheConnection();
    void severalClientsAtOnce();
    void aRefusedConnectionFailsOnce();
    void aSilentServerRunsOutOfTime();
    void cancelIsSilent();
    void proxiesAreReadFromText();
    void onlyTrustedProxiesAreBelieved();
};

void tst_Connection::textArrivesUnchanged()
{
    Pair l_pair;
    QVERIFY(l_pair.open());
    QCOMPARE(l_pair.server->peerAddress(), QHostAddress(QHostAddress::LocalHost));
    QSignalSpy l_at_server(l_pair.server.get(), &Connection::textReceived);
    QSignalSpy l_at_client(l_pair.client.get(), &Connection::textReceived);

    // No ending, two packets, and letters outside ASCII: it is all just text.
    l_pair.client->send("no ending");
    l_pair.client->send("CH#1#%CH#2#%");
    l_pair.server->send(QString::fromUtf8("Grüße 漢"));
    QTRY_COMPARE(l_at_server.size(), 2);
    QTRY_COMPARE(l_at_client.size(), 1);
    QCOMPARE(l_at_server.at(0).at(0).toString(), QString("no ending"));
    QCOMPARE(l_at_server.at(1).at(0).toString(), QString("CH#1#%CH#2#%"));
    QCOMPARE(l_at_client.at(0).at(0).toString(), QString::fromUtf8("Grüße 漢"));
}

void tst_Connection::closingIsCleanOnBothSides_data()
{
    QTest::addColumn<bool>("by_server");
    QTest::newRow("the server closes") << true;
    QTest::newRow("the client closes") << false;
}

void tst_Connection::closingIsCleanOnBothSides()
{
    QFETCH(bool, by_server);
    Pair l_pair;
    QVERIFY(l_pair.open());
    QSignalSpy l_at_server(l_pair.server.get(), &Connection::closed);
    QSignalSpy l_at_client(l_pair.client.get(), &Connection::closed);
    Connection *l_closing = by_server ? l_pair.server.get() : l_pair.client.get();
    Connection *l_other = by_server ? l_pair.client.get() : l_pair.server.get();
    QSignalSpy l_text(l_closing, &Connection::textReceived);

    l_other->send("too late");
    l_closing->close();
    l_closing->close();
    // Only later, so whoever closes it can finish first.
    QCOMPARE(l_at_server.size() + l_at_client.size(), 0);
    QVERIFY(!l_closing->isOpen());
    l_closing->send("nobody hears this");
    QTRY_COMPARE(l_at_server.size(), 1);
    QTRY_COMPARE(l_at_client.size(), 1);
    QTest::qWait(50);
    QCOMPARE(l_at_server.size(), 1);
    QCOMPARE(l_text.size(), 0);
    QCOMPARE(l_at_server.at(0).at(0).value<DisconnectKind>(), DisconnectKind::Clean);
    QCOMPARE(l_at_client.at(0).at(0).value<DisconnectKind>(), DisconnectKind::Clean);
}

void tst_Connection::aDeadConnectionIsLost()
{
    Pair l_pair;
    QVERIFY(l_pair.open());
    QSignalSpy l_closed(l_pair.server.get(), &Connection::closed);
    l_pair.client->findChild<QWebSocket *>()->abort();
    QTRY_COMPARE(l_closed.size(), 1);
    QCOMPARE(l_closed.at(0).at(0).value<DisconnectKind>(), DisconnectKind::Lost);
}

void tst_Connection::aTextThatIsTooLongClosesTheConnection()
{
    Pair l_pair;
    QVERIFY(l_pair.open(100));
    QSignalSpy l_text(l_pair.server.get(), &Connection::textReceived);
    QSignalSpy l_closed(l_pair.server.get(), &Connection::closed);

    // Bytes count, not letters: these are three bytes each.
    l_pair.client->send(QString(33, QChar(0x6F22)));
    QTRY_COMPARE(l_text.size(), 1);
    l_pair.client->send(QString(100, 'a'));
    QTRY_COMPARE(l_text.size(), 2);
    QVERIFY(l_pair.server->isOpen());
    l_pair.client->send(QString(34, QChar(0x6F22)));
    QTRY_COMPARE(l_closed.size(), 1);
    QCOMPARE(l_closed.at(0).at(0).value<DisconnectKind>(), DisconnectKind::Clean);
    QCOMPARE(l_text.size(), 2);
}

void tst_Connection::severalClientsAtOnce()
{
    Listener l_listener;
    QList<Connection *> l_connections;
    connect(&l_listener, &Listener::connected, &l_listener, [&](Connection *c) { c->setParent(&l_listener); l_connections << c; });
    QVERIFY(l_listener.listen(QHostAddress::LocalHost, 0));
    QList<Connector *> l_connectors;
    QList<Connection *> l_clients;
    for (int i = 0; i < 20; i++) {
        auto *l_connector = new Connector(&l_listener);
        connect(l_connector, &Connector::connected, l_connector, [&, l_connector](Connection *c) { c->setParent(l_connector); l_clients << c; });
        l_connector->open(QNetworkRequest(QUrl(QString("ws://127.0.0.1:%1").arg(l_listener.port()))));
    }
    QTRY_COMPARE(l_connections.size(), 20);
    QTRY_COMPARE(l_clients.size(), 20);
}

void tst_Connection::aRefusedConnectionFailsOnce()
{
    QTcpServer l_taken;
    QVERIFY(l_taken.listen(QHostAddress::LocalHost, 0));
    const quint16 l_port = l_taken.serverPort();

    // The port is in use.
    Listener l_listener;
    QVERIFY(!l_listener.listen(QHostAddress::LocalHost, l_port));
    QVERIFY(!l_listener.lastError().isEmpty());

    // And then nobody is there.
    l_taken.close();
    Connector l_connector;
    QSignalSpy l_failed(&l_connector, &Connector::failed);
    QSignalSpy l_connected(&l_connector, &Connector::connected);
    l_connector.open(QNetworkRequest(QUrl(QString("ws://127.0.0.1:%1").arg(l_port))));
    QTRY_COMPARE_WITH_TIMEOUT(l_failed.size(), 1, 10000);
    QVERIFY(!l_failed.at(0).at(0).toString().isEmpty());
    QTest::qWait(50);
    QCOMPARE(l_failed.size(), 1);
    QCOMPARE(l_connected.size(), 0);
}

void tst_Connection::aSilentServerRunsOutOfTime()
{
    // Accepts the connection and then says nothing.
    QTcpServer l_silent;
    QVERIFY(l_silent.listen(QHostAddress::LocalHost, 0));
    Connector l_connector;
    QSignalSpy l_failed(&l_connector, &Connector::failed);
    l_connector.open(QNetworkRequest(QUrl(QString("ws://127.0.0.1:%1").arg(l_silent.serverPort()))), 100);
    QTRY_COMPARE(l_failed.size(), 1);
}

void tst_Connection::cancelIsSilent()
{
    QTcpServer l_silent;
    QVERIFY(l_silent.listen(QHostAddress::LocalHost, 0));
    Connector l_connector;
    QSignalSpy l_failed(&l_connector, &Connector::failed);
    l_connector.open(QNetworkRequest(QUrl(QString("ws://127.0.0.1:%1").arg(l_silent.serverPort()))), 50);
    l_connector.cancel();
    QTest::qWait(150);
    QCOMPARE(l_failed.size(), 0);
}

void tst_Connection::proxiesAreReadFromText()
{
    QStringList l_invalid;
    const TrustedProxyList l_list = parseTrustedProxies("10.0.0.0/8, 192.168.1.5 , not-an-ip, ", &l_invalid);
    QCOMPARE(l_list.size(), 2);
    QCOMPARE(l_list.at(1).first, QHostAddress("192.168.1.5"));
    QCOMPARE(l_list.at(1).second, 32);
    QCOMPARE(l_invalid, QStringList{"not-an-ip"});
    QVERIFY(parseTrustedProxies("").isEmpty());

    QVERIFY(isTrustedProxy(QHostAddress("127.0.0.1"), {}));
    QVERIFY(isTrustedProxy(QHostAddress("::1"), {}));
    QVERIFY(isTrustedProxy(QHostAddress("::ffff:127.0.0.1"), {}));
    QVERIFY(!isTrustedProxy(QHostAddress("203.0.113.9"), {}));
    QVERIFY(isTrustedProxy(QHostAddress("10.1.2.3"), l_list));
    QVERIFY(!isTrustedProxy(QHostAddress("11.0.0.1"), l_list));
}

void tst_Connection::onlyTrustedProxiesAreBelieved()
{
    const QHostAddress l_proxy("127.0.0.1");
    const QHostAddress l_stranger("203.0.113.9");

    QNetworkRequest l_request;
    l_request.setRawHeader("x-forwarded-for", "1.2.3.4, 198.51.100.7");
    QCOMPARE(realAddress(l_stranger, l_request, {}), l_stranger);
    // The first one was written by the client, the last by the proxy.
    QCOMPARE(realAddress(l_proxy, l_request, {}), QHostAddress("198.51.100.7"));

    // One that the proxy does not write could come from the client.
    l_request.setRawHeader("x-real-ip", "198.51.100.8");
    QCOMPARE(realAddress(l_proxy, l_request, {}), QHostAddress("198.51.100.7"));
    QCOMPARE(realAddress(l_proxy, l_request, {}, "x-real-ip"), QHostAddress("198.51.100.8"));
    QVERIFY(!isProxyHeaderUnsure(l_proxy, l_request, {}, {}));
    QNetworkRequest l_only_real_ip;
    l_only_real_ip.setRawHeader("x-real-ip", "198.51.100.8");
    QCOMPARE(realAddress(l_proxy, l_only_real_ip, {}), QHostAddress("198.51.100.8"));
    QVERIFY(isProxyHeaderUnsure(l_proxy, l_only_real_ip, {}, {}));
    QVERIFY(!isProxyHeaderUnsure(l_proxy, l_only_real_ip, {}, "x-real-ip"));
    QCOMPARE(realAddress(l_proxy, l_only_real_ip, {}, "x-forwarded-for"), l_proxy);

    // Two proxies in a row, the first of them in an IPv4 network that the
    // socket writes as IPv6.
    const TrustedProxyList l_networks = parseTrustedProxies("10.0.0.0/8");
    QNetworkRequest l_twice;
    l_twice.setRawHeader("x-forwarded-for", "1.2.3.4, 198.51.100.7, 10.0.0.2");
    QCOMPARE(realAddress(QHostAddress("::ffff:10.0.0.1"), l_twice, l_networks), QHostAddress("198.51.100.7"));
    // Nobody but a proxy: written like any other IPv4 address.
    QCOMPARE(realAddress(QHostAddress("::ffff:203.0.113.9"), l_twice, l_networks).toString(), QString("203.0.113.9"));

    QCOMPARE(realAddress(l_stranger, l_request, {}), l_stranger);

    l_request.setRawHeader("x-real-ip", "garbage");
    l_request.setRawHeader("x-forwarded-for", "also garbage");
    QCOMPARE(realAddress(l_proxy, l_request, {}), l_proxy);
}

QTEST_GUILESS_MAIN(tst_Connection)
#include "tst_connection.moc"
