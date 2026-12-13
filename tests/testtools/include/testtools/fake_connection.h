// AI-generated: written by Claude.
#pragma once

#include "connection/connection.h"
#include "protocol/ao2_format.h"

#include <QHostAddress>
#include <QList>

namespace akashi {

// A connection that stays in memory, standing in for the network.
class FakeConnection : public Connection
{
  public:
    explicit FakeConnection(bool f_open = true, QObject *parent = nullptr) :
        Connection(parent),
        m_open(f_open)
    {
    }

    QHostAddress peerAddress() const override { return m_peer; }
    bool isOpen() const override { return m_open; }

    // The session reads the address once, when it takes the connection.
    void setPeerAddress(const QHostAddress &f_peer) { m_peer = f_peer; }

    void send(const QString &f_text) override
    {
        if (m_open) {
            written.append(Ao2Format().read(f_text));
        }
    }

    void close() override { end(DisconnectKind::Clean); }

    // The connection breaks off without a goodbye.
    void lose() { end(DisconnectKind::Lost); }

    // The other side sends this packet.
    void receive(const Packet &f_packet) { Q_EMIT textReceived(Ao2Format().write(f_packet)); }

    QList<Packet> written;

  private:
    void end(DisconnectKind f_kind)
    {
        if (!m_open) {
            return;
        }
        m_open = false;
        Q_EMIT closed(f_kind);
    }

    bool m_open;
    QHostAddress m_peer = QHostAddress::LocalHost;
};

} // namespace akashi
