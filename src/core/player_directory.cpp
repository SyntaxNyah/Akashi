#include "core/player_directory.h"

#include "core/client_identity.h"
#include "core/client_session.h"
#include "shared/address.h"

#include <algorithm>
#include <functional>

namespace akashi {

QString PlayerDirectory::serviceId() const
{
    return QStringLiteral("akashi.players");
}

ServiceVersion PlayerDirectory::serviceVersion() const
{
    return {1, 1, 0};
}

void PlayerDirectory::setCapacity(int f_capacity)
{
    clear();
    for (int i = f_capacity - 1; i >= 0; i--) {
        m_free_ids.append(i);
    }
}

bool PlayerDirectory::isFull() const
{
    return m_free_ids.isEmpty() && m_resting_ids.isEmpty();
}

void PlayerDirectory::setIdAssignment(IdAssignment f_assignment)
{
    m_take_free_id = f_assignment == IdAssignment::Lowest
                         ? &PlayerDirectory::takeLowestId
                         : &PlayerDirectory::takeLastFreedId;
}

void PlayerDirectory::setIdRest(int f_milliseconds)
{
    m_id_rest_ms = f_milliseconds;
}

void PlayerDirectory::freeId(int f_id)
{
    if (m_id_rest_ms > 0) {
        m_resting_ids.append({f_id, QDeadlineTimer(m_id_rest_ms)});
    }
    else {
        m_free_ids.append(f_id);
    }
}

void PlayerDirectory::endIdRests()
{
    while (!m_resting_ids.isEmpty() && (m_free_ids.isEmpty() || m_resting_ids.constFirst().until.hasExpired())) {
        m_free_ids.append(m_resting_ids.takeFirst().id);
    }
}

int PlayerDirectory::takeId()
{
    endIdRests();
    if (m_free_ids.isEmpty()) {
        return -1;
    }
    return std::invoke(m_take_free_id, this);
}

int PlayerDirectory::takeLastFreedId()
{
    return m_free_ids.takeLast();
}

int PlayerDirectory::takeLowestId()
{
    const auto l_lowest = std::min_element(m_free_ids.cbegin(), m_free_ids.cend());
    return m_free_ids.takeAt(l_lowest - m_free_ids.cbegin());
}

void PlayerDirectory::returnId(int f_id)
{
    m_free_ids.append(f_id);
}

void PlayerDirectory::addSession(akashi::ClientSession *f_client)
{
    m_clients.append(f_client);
    for (ClientIdentity *l_identity : std::as_const(f_client->identities)) {
        addIdentity(l_identity);
    }
}

void PlayerDirectory::addIdentity(ClientIdentity *f_identity)
{
    Q_ASSERT(!m_identities.contains(f_identity->id()));
    m_identities.insert(f_identity->id(), f_identity);
    ++m_ip_counts[addressOwner(f_identity->session()->remoteIp())];
}

void PlayerDirectory::removeIdentity(ClientIdentity *f_identity)
{
    if (m_identities.remove(f_identity->id()) == 0) {
        return;
    }
    freeId(f_identity->id());
    const auto l_count = m_ip_counts.find(addressOwner(f_identity->session()->remoteIp()));
    if (l_count != m_ip_counts.end() && --l_count.value() <= 0) {
        m_ip_counts.erase(l_count);
    }
}

void PlayerDirectory::removeSession(int f_id)
{
    akashi::ClientSession *l_client = sessionById(f_id);
    if (!l_client) {
        return;
    }
    m_clients.removeAll(l_client);
    for (ClientIdentity *l_identity : std::as_const(l_client->identities)) {
        removeIdentity(l_identity);
    }
}

int PlayerDirectory::joinedCount() const
{
    return static_cast<int>(std::count_if(m_identities.begin(), m_identities.end(), [](const ClientIdentity *f_identity) { return f_identity->session()->isJoined(); }));
}

QList<ClientSession *> PlayerDirectory::sessionsByIpid(const QString &f_ipid) const
{
    QList<ClientSession *> l_found;
    std::copy_if(m_clients.begin(), m_clients.end(), std::back_inserter(l_found), [&](const ClientSession *f_client) { return f_client->ipid() == f_ipid; });
    return l_found;
}

QList<ClientSession *> PlayerDirectory::sessionsByHwid(const QString &f_hwid) const
{
    QList<ClientSession *> l_found;
    std::copy_if(m_clients.begin(), m_clients.end(), std::back_inserter(l_found), [&](const ClientSession *f_client) { return f_client->hwid() == f_hwid; });
    return l_found;
}

QList<ClientSession *> PlayerDirectory::clientsOfPerson(const QString &f_ipid, const QString &f_hwid) const
{
    // Somebody named by a hardware id can have no IPID.
    QList<ClientSession *> l_found = f_ipid.isEmpty() ? QList<ClientSession *>() : sessionsByIpid(f_ipid);
    if (f_hwid.isEmpty()) {
        return l_found;
    }
    const QList<ClientSession *> l_same_hwid = sessionsByHwid(f_hwid);
    for (ClientSession *l_client : l_same_hwid) {
        if (!l_found.contains(l_client)) {
            l_found.append(l_client);
        }
    }
    return l_found;
}

int PlayerDirectory::sameIpCount(const QHostAddress &f_ip) const
{
    return m_ip_counts.value(addressOwner(f_ip));
}

akashi::ClientSession *PlayerDirectory::sessionById(int f_id) const
{
    const ClientIdentity *l_identity = identityById(f_id);
    return l_identity ? l_identity->session() : nullptr;
}

ClientIdentity *PlayerDirectory::identityById(int f_id) const
{
    return m_identities.value(f_id);
}

QList<ClientIdentity *> PlayerDirectory::identities() const
{
    QList<ClientIdentity *> l_identities;
    for (const ClientSession *l_client : m_clients) {
        l_identities.append(l_client->identities);
    }
    return l_identities;
}

QVector<akashi::ClientSession *> PlayerDirectory::sessions() const
{
    return m_clients;
}

int PlayerDirectory::clientCount() const
{
    return m_clients.size();
}

void PlayerDirectory::clear()
{
    m_clients.clear();
    m_identities.clear();
    m_free_ids.clear();
    m_resting_ids.clear();
    m_ip_counts.clear();
}

} // namespace akashi
