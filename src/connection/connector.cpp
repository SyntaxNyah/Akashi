#include "connection/connector.h"

#include "connection/connection.h"

#include <QTimer>
#include <QWebSocket>

namespace akashi {

Connector::Connector(QObject *parent) :
    QObject(parent),
    m_timeout(new QTimer(this))
{
    m_timeout->setSingleShot(true);
    connect(m_timeout, &QTimer::timeout, this, [this] { fail(tr("The server did not answer in time.")); });
}

Connector::~Connector()
{
    cancel();
}

void Connector::open(const QNetworkRequest &f_request, int f_timeout_ms)
{
    cancel();
    m_socket = new QWebSocket(QString(), QWebSocketProtocol::VersionLatest, this);
    connect(m_socket, &QWebSocket::connected, this, [this] {
        QWebSocket *l_socket = m_socket;
        m_socket = nullptr;
        m_timeout->stop();
        disconnect(l_socket, nullptr, this, nullptr);
        Q_EMIT connected(new Connection(l_socket, l_socket->peerAddress()));
    });
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    connect(m_socket, &QWebSocket::errorOccurred, this, [this] { fail(m_socket->errorString()); });
#else
    connect(m_socket, qOverload<QAbstractSocket::SocketError>(&QWebSocket::error), this, [this] { fail(m_socket->errorString()); });
#endif
    connect(m_socket, &QWebSocket::disconnected, this, [this] { fail(m_socket->errorString()); });
    m_timeout->start(f_timeout_ms);
    m_socket->open(f_request);
}

void Connector::cancel()
{
    m_timeout->stop();
    if (!m_socket) {
        return;
    }
    QWebSocket *l_socket = m_socket;
    m_socket = nullptr;
    disconnect(l_socket, nullptr, this, nullptr);
    l_socket->abort();
    l_socket->deleteLater();
}

void Connector::fail(const QString &f_reason)
{
    cancel();
    Q_EMIT failed(f_reason);
}

} // namespace akashi
