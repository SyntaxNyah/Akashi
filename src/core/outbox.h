#pragma once

#include "akashi_core_export.h"
#include "protocol/ao2_format.h"
#include "protocol/packet.h"

#include <QPointer>
#include <QQueue>

namespace akashi {

class Connection;
class PacketInterceptors;

// Sends packets to one client. While its connection is down it keeps them, and
// the next connection gets them.
class AKASHI_CORE_EXPORT Outbox
{
  public:
    // Interceptors are optional. They see every packet first and may drop it.
    Outbox(int f_session_id, const PacketInterceptors *f_interceptors);

    // Sends what was kept. False when some of it was lost, because only the
    // last 512 packets are kept.
    bool setConnection(Connection *f_connection);

    void send(const Packet &f_packet);
    void closeConnection();

    int waitingCount() const { return m_waiting.size(); }

  private:
    int m_session_id;
    const PacketInterceptors *m_interceptors;
    QPointer<Connection> m_connection;
    // What this client speaks.
    Ao2Format m_format;
    QQueue<Packet> m_waiting;
    bool m_has_lost_packets = false;
};

} // namespace akashi
