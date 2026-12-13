#include "connection/listener.h"

#include "connection/connection.h"

#include <QWebSocket>
#include <QWebSocketServer>

namespace akashi {

Listener::Listener(QObject *parent) :
    QObject(parent),
    m_server(new QWebSocketServer(QStringLiteral("Akashi"), QWebSocketServer::NonSecureMode, this))
{
    connect(m_server, &QWebSocketServer::newConnection, this, &Listener::onNewConnection);
}

void Listener::setTrustedProxies(const TrustedProxyList &f_proxies, const QByteArray &f_header)
{
    m_trusted_proxies = f_proxies;
    m_proxy_header = f_header;
}

void Listener::setMaxTextSize(quint64 f_bytes)
{
    m_max_text_size = f_bytes;
}

bool Listener::listen(const QHostAddress &f_address, quint16 f_port)
{
    return m_server->listen(f_address, f_port);
}

QString Listener::lastError() const
{
    return m_server->errorString();
}

quint16 Listener::port() const
{
    return m_server->serverPort();
}

void Listener::onNewConnection()
{
    while (QWebSocket *l_socket = m_server->nextPendingConnection()) {
        const QHostAddress l_address = realAddress(l_socket->peerAddress(), l_socket->request(), m_trusted_proxies, m_proxy_header);
        if (!m_has_warned && isProxyHeaderUnsure(l_socket->peerAddress(), l_socket->request(), m_trusted_proxies, m_proxy_header)) {
            m_has_warned = true;
            Q_EMIT proxyHeaderUnsure();
        }
        auto *l_connection = new Connection(l_socket, l_address);
        if (m_max_text_size > 0) {
            l_connection->setMaxTextSize(m_max_text_size);
        }
        Q_EMIT connected(l_connection);
    }
}

} // namespace akashi
