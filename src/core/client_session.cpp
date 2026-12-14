#include "core/client_session.h"

#include "akashi/logging_categories.h"
#include "core/server_settings.h"
#include "packets/packet_service.h"
#include "protocol/ao2/moderation.h"
#include "protocol/ao2/names.h"

#include <QDateTime>

#include <algorithm>

namespace akashi {

// How long a connection may sit unidentified before it is dropped. A stock
// client identifies within its first second; anything silent this long is a
// dead or hostile connection taking up a place.
static const int IDENTIFICATION_TIMEOUT_MS = 60000;

// Larger packets are dropped.
static const int LONGEST_PACKET = 16384;

ClientSession::ClientSession(const Parts &f_parts, Connection *f_connection, int f_id, QObject *parent) :
    QObject(parent),
    m_settings(f_parts.identity.settings),
    m_packets(f_parts.packets),
    m_person(f_id, m_packets ? &m_packets->outboundInterceptors() : nullptr)
{
    m_person.identities.append(new ClientIdentity(f_id, m_person, f_parts.identity));
    m_person.active_identity = m_person.identities.first();
    setConnection(f_connection);

    m_afk_timer.setSingleShot(true);
    connect(&m_afk_timer, &QTimer::timeout, this, &ClientSession::onAfkTimeout);

    m_reconnect_timer.setSingleShot(true);
    connect(&m_reconnect_timer, &QTimer::timeout, this, &ClientSession::reconnectTimedOut);

    QTimer::singleShot(IDENTIFICATION_TIMEOUT_MS, this, [this] {
        if (!m_person.isIdentified()) {
            m_connection->close();
        }
    });
}

void ClientSession::waitForReconnect(int f_grace_seconds)
{
    m_is_waiting = true;
    m_reconnect_timer.start(f_grace_seconds * 1000);
}

void ClientSession::cancelReconnectWait()
{
    m_is_waiting = false;
    m_reconnect_timer.stop();
}

void ClientSession::setConnection(Connection *f_connection)
{
    if (m_connection) {
        disconnect(m_connection, nullptr, this, nullptr);
        m_connection->deleteLater();
    }
    cancelReconnectWait();

    m_connection = f_connection;
    m_connection->setParent(this);
    m_person.address = m_connection->peerAddress();

    connect(m_connection, &Connection::textReceived, this, &ClientSession::handleText);
    connect(m_connection, &Connection::closed, this, &ClientSession::connectionClosed);

    if (!m_person.outbox.setConnection(m_connection) && m_settings) {
        identity().sendServerMessage("Some messages sent while your connection was down were lost.");
    }
}

void ClientSession::handleText(const QString &f_text)
{
    const QList<Packet> l_packets = m_format.read(f_text);
    for (const Packet &l_packet : l_packets) {
        // One of the packets before may have ended the connection.
        if (!m_connection->isOpen()) {
            return;
        }
        Q_EMIT packetReceived(l_packet);
        handlePacket(l_packet);
        if (l_packet.header() != QLatin1String(ao2::HEADER_MEX)) {
            m_person.next_extras.reset();
        }
    }
}

bool ClientSession::isWithinLimit()
{
    const qint64 l_second = QDateTime::currentSecsSinceEpoch();
    if (m_packet_second < l_second) {
        m_packet_second = l_second;
        m_packet_count = 0;
    }
    ++m_packet_count;

    const int l_hard_limit = m_settings->packet_rate_limit_hard();
    const int l_soft_limit = m_settings->packet_rate_limit_soft();
    if (l_hard_limit > 0 && m_packet_count >= l_hard_limit) {
        m_person.write(ao2::DisconnectToClient{.reason = "You have been disconnected for sending messages too quickly."}.write());
        m_connection->close();
        return false;
    }
    if (l_soft_limit > 0 && m_packet_count >= l_soft_limit) {
        identity().sendServerMessage("You are sending messages too quickly. Please slow down.");
    }
    return true;
}

void ClientSession::handlePacket(const Packet &f_packet)
{
#ifdef NET_DEBUG
    qCDebug(akashiNet) << "Received packet:" << f_packet.header() << ":" << f_packet.fields() << "args length:" << f_packet.fieldCount();
#endif
    if (!m_packets) {
        return;
    }
    // A message and the MEX in front of it count as one. Unreadable data still
    // counts towards the limit.
    const bool l_was_counted = m_person.next_extras && f_packet.header() == QLatin1String(ao2::HEADER_MS);
    if ((!l_was_counted && !isWithinLimit()) || f_packet.isNull() || f_packet.contentSize() > LONGEST_PACKET) {
        return;
    }
    // A header nobody registered is dropped.
    const auto l_spec = m_packets->handlers().spec(f_packet.header());
    if (!l_spec) {
        return;
    }
    if (f_packet.player() != Packet::NO_PLAYER) {
        const auto l_player = std::find_if(m_person.identities.cbegin(), m_person.identities.cend(), [&f_packet](const ClientIdentity *f_identity) { return f_identity->id() == f_packet.player(); });
        // It may have left while the packet was on its way.
        if (l_player == m_person.identities.cend()) {
            return;
        }
        m_person.active_identity = *l_player;
    }
    if (identity().canPerform(l_spec->required_permission)) {
        resetAfk(f_packet.header());
        m_packets->handlers().handler(f_packet.header())(f_packet, identity());
    }
    m_person.active_identity = m_person.identities.first();
}

void ClientSession::resetAfk(const QString &f_header)
{
    if (f_header == QLatin1String(ao2::HEADER_CH) || !m_person.isJoined()) {
        return;
    }
    if (m_person.isAfk()) {
        identity().sendServerMessage("You are no longer AFK.");
        m_person.setAfk(false);
    }
    m_afk_timer.start(m_settings->afk_timeout() * 1000);
}

void ClientSession::onAfkTimeout()
{
    if (!m_person.isAfk()) {
        identity().sendServerMessage("You are now AFK.");
        m_person.setAfk(true);
    }
}

} // namespace akashi
