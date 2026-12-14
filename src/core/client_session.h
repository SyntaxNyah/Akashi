#pragma once

#include "akashi_core_export.h"
#include "connection/connection.h"
#include "core/client_identity.h"
#include "core/client_person.h"
#include "protocol/ao2_format.h"

#include <QObject>
#include <QString>
#include <QTimer>

namespace akashi {

class PacketService;

// One connection: what comes in over it, the packet limit, and the wait for
// somebody who lost it. Whom it belongs to is in ClientPerson, and what they
// play is in their ClientIdentity. What a packet does is in the handlers of
// PacketRegistry.
class AKASHI_CORE_EXPORT ClientSession : public QObject
{
    Q_OBJECT

  public:
    struct Parts
    {
        // For the players of this connection.
        ClientIdentity::Parts identity;
        // Without it the packets are only passed on.
        PacketService *packets = nullptr;
    };

    // Takes ownership of the connection. The session outlives any one socket:
    // its signals are the stable surface the server connects to, so a
    // reconnect can bind a fresh connection to the same session.
    ClientSession(const Parts &f_parts, Connection *f_connection, int f_id, QObject *parent = nullptr);

    ClientPerson &person() { return m_person; }
    const ClientPerson &person() const { return m_person; }
    // The one that the packet being handled is about, and otherwise the first.
    ClientIdentity &identity() const { return *m_person.active_identity; }

    // Adopts a new connection for this session, replacing and deleting the
    // old one. It gets the packets that had to wait.
    void setConnection(Connection *f_connection);

    // Keeps the session alive after its connection was lost: the characters
    // stay visible and packets wait for them, until either a new
    // connection comes (the person came back) or the timer runs out and
    // reconnectTimedOut() tells the server to delete the session.
    void waitForReconnect(int f_grace_seconds);

    // Stops waiting, either because the person is back or because the server
    // needs the place. setConnection calls this when a new one comes.
    void cancelReconnectWait();

    bool isWaitingForReconnect() const { return m_is_waiting; }

  Q_SIGNALS:
    // Every packet that arrives, and the end of the connection.
    void packetReceived(const akashi::Packet &f_packet);
    void connectionClosed(akashi::DisconnectKind f_kind);

    // The reconnect wait ran out with nobody coming back; the server
    // deletes the session on this.
    void reconnectTimedOut();

  private:
    // Turns text from the connection into packets. Text that cannot be read
    // becomes a null packet, so it still counts towards the message limit.
    void handleText(const QString &f_text);
    // Checks the limits, finds the player it is about and calls the handler.
    void handlePacket(const Packet &f_packet);
    // False when there were too many, and then the connection is closed.
    bool isWithinLimit();

    // Any packet except the keepalive counts as activity.
    void resetAfk(const QString &f_header);
    void onAfkTimeout();

    const ServerSettings *m_settings;
    PacketService *m_packets;
    ClientPerson m_person;
    Connection *m_connection = nullptr;
    // What this client speaks.
    Ao2Format m_format;

    bool m_is_waiting = false;
    QTimer m_reconnect_timer;
    QTimer m_afk_timer;

    // The packet limit counts every second anew.
    qint64 m_packet_second = 0;
    int m_packet_count = 0;
};

} // namespace akashi
