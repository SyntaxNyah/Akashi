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

    void setTrustedProxies(const TrustedProxyList &f_proxies);

    // See Connection::setMaxTextSize(); applies to connections that come after.
    void setMaxTextSize(quint64 f_bytes);

    // Port 0 takes any free one, which port() then tells.
    bool listen(const QHostAddress &f_address, quint16 f_port);
    QString lastError() const;
    quint16 port() const;

  Q_SIGNALS:
    // The connection has no parent: whoever takes the signal owns it.
    void connected(akashi::Connection *f_connection);

  private:
    void onNewConnection();

    QWebSocketServer *m_server;
    TrustedProxyList m_trusted_proxies;
    quint64 m_max_text_size = 0;
};

} // namespace akashi
