#pragma once

#include "connection/export.h"
#include "connection/proxy.h"

#include <QHostAddress>
#include <QObject>
#include <QString>

class QWebSocketServer;

namespace akashi {

class Connection;

// The server's side: waits on one port and hands out every connection.
class CONNECTION_EXPORT Listener : public QObject
{
    Q_OBJECT

  public:
    explicit Listener(QObject *parent = nullptr);

    // f_header is the one that they write, see realAddress().
    void setTrustedProxies(const TrustedProxyList &f_proxies, const QByteArray &f_header = {});

    // See Connection::setMaxTextSize(); applies to connections that come after.
    void setMaxTextSize(quint64 f_bytes);

    // Port 0 takes any free one, which port() then tells.
    bool listen(const QHostAddress &f_address, quint16 f_port);
    QString lastError() const;
    quint16 port() const;

  Q_SIGNALS:
    // The connection has no parent: whoever takes the signal owns it.
    void connected(akashi::Connection *f_connection);
    // Once, when a proxy only sends x-real-ip and nobody said that this is its
    // header: then a client can write x-forwarded-for and is believed.
    void proxyHeaderUnsure();

  private:
    void onNewConnection();

    QWebSocketServer *m_server;
    TrustedProxyList m_trusted_proxies;
    QByteArray m_proxy_header;
    bool m_has_warned = false;
    quint64 m_max_text_size = 0;
};

} // namespace akashi
