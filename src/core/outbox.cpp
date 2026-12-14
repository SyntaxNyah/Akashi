#include "core/outbox.h"

#include "connection/connection.h"
#include "packets/packet_interceptors.h"

#include <utility>

namespace akashi {

// So that somebody who does not come back costs little memory.
static const int WAITING_PACKETS_LIMIT = 512;

Outbox::Outbox(int f_session_id, const PacketInterceptors *f_interceptors) :
    m_session_id(f_session_id),
    m_interceptors(f_interceptors)
{}

bool Outbox::setConnection(Connection *f_connection)
{
    m_connection = f_connection;
    while (!m_waiting.isEmpty() && m_connection->isOpen()) {
        m_connection->send(m_format.write(m_waiting.dequeue()));
    }
    return !std::exchange(m_has_lost_packets, false);
}

void Outbox::send(const Packet &f_packet)
{
    Packet l_packet = f_packet;
    if (m_interceptors && !m_interceptors->intercept(l_packet, m_session_id)) {
        return;
    }
    if (m_connection && m_connection->isOpen()) {
        m_connection->send(m_format.write(l_packet));
        return;
    }
    if (m_waiting.size() >= WAITING_PACKETS_LIMIT) {
        m_waiting.dequeue();
        m_has_lost_packets = true;
    }
    m_waiting.enqueue(l_packet);
}

void Outbox::closeConnection()
{
    if (m_connection) {
        m_connection->close();
    }
}

} // namespace akashi
