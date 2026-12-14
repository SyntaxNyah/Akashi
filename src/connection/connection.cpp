#include "connection/connection.h"

#include <QTimer>
#include <QWebSocket>

// How often the other side is asked for a sign of life, and how many questions
// may go unanswered. Qt and browsers answer by themselves, so a missing answer
// means a dead connection or a frozen program, not a busy one.
static const int PING_INTERVAL_MS = 30000;
static const int MAX_UNANSWERED_PINGS = 2;

// How long the other side has to agree to a close.
static const int CLOSE_GRACE_MS = 10000;

namespace akashi {

Connection::Connection(QObject *parent) :
    QObject(parent)
{
}

Connection::Connection(QWebSocket *f_socket, const QHostAddress &f_peer_address, QObject *parent) :
    QObject(parent),
    m_socket(f_socket),
    m_peer_address(f_peer_address)
{
    m_socket->setParent(this);
    connect(m_socket, &QWebSocket::textMessageReceived, this, [this](const QString &f_text) {
        if (isOpen()) {
            Q_EMIT textReceived(f_text);
        }
    });
    connect(m_socket, &QWebSocket::disconnected, this, &Connection::onDisconnected);
    connect(m_socket, &QWebSocket::pong, this, [this] { m_unanswered_pings = 0; });

    m_ping_timer = new QTimer(this);
    connect(m_ping_timer, &QTimer::timeout, this, &Connection::checkAlive);
    m_ping_timer->start(PING_INTERVAL_MS);

    // The socket also closes by itself: when the other side says goodbye, and
    // when a text is too long.
    m_grace_timer = new QTimer(this);
    m_grace_timer->setSingleShot(true);
    connect(m_grace_timer, &QTimer::timeout, this, [this] { drop(DisconnectKind::Clean); });
    connect(m_socket, &QWebSocket::aboutToClose, this, &Connection::startGracePeriod);
}

Connection::~Connection()
{
    // The socket says goodbye while it is destroyed; by then this object is
    // half gone and must not hear it.
    if (m_socket) {
        disconnect(m_socket, nullptr, this, nullptr);
    }
}

QHostAddress Connection::peerAddress() const
{
    return m_peer_address;
}

bool Connection::isOpen() const
{
    return m_socket && !m_closing && !m_reported && m_socket->state() == QAbstractSocket::ConnectedState;
}

void Connection::send(const QString &f_text)
{
    if (isOpen()) {
        m_socket->sendTextMessage(f_text);
    }
}

void Connection::close()
{
    if (!m_socket || m_closing || m_reported) {
        return;
    }
    m_closing = true;
    startGracePeriod();
    m_socket->close(QWebSocketProtocol::CloseCodeNormal);
}

void Connection::setMaxTextSize(quint64 f_bytes)
{
    if (m_socket) {
        m_socket->setMaxAllowedIncomingFrameSize(f_bytes);
        m_socket->setMaxAllowedIncomingMessageSize(f_bytes);
    }
}

void Connection::startGracePeriod()
{
    if (!m_grace_timer->isActive() && !m_reported) {
        m_grace_timer->start(CLOSE_GRACE_MS);
    }
}

void Connection::onDisconnected()
{
    // The close code is no help here: Qt says "normal" for a connection that
    // broke off, too. But a goodbye from either side starts the grace period.
    const DisconnectKind l_kind = m_grace_timer->isActive() ? DisconnectKind::Clean : DisconnectKind::Lost;
    // Some versions of Qt end the connection inside close(), others after it.
    // Whoever closes one is always done before the end is told.
    QTimer::singleShot(0, this, [this, l_kind] { report(l_kind); });
}

void Connection::checkAlive()
{
    if (m_unanswered_pings >= MAX_UNANSWERED_PINGS) {
        drop(DisconnectKind::Lost);
        return;
    }
    ++m_unanswered_pings;
    m_socket->ping();
}

void Connection::drop(DisconnectKind f_kind)
{
    if (m_reported) {
        return;
    }
    // Aborting makes the socket report an end of its own, which would be told
    // as the wrong kind.
    disconnect(m_socket, &QWebSocket::disconnected, this, &Connection::onDisconnected);
    m_socket->abort();
    report(f_kind);
}

void Connection::report(DisconnectKind f_kind)
{
    if (m_reported) {
        return;
    }
    m_reported = true;
    m_ping_timer->stop();
    m_grace_timer->stop();
    Q_EMIT closed(f_kind);
}

} // namespace akashi
