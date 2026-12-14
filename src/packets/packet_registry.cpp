#include "packets/packet_registry.h"

#include "shared/owned_registry.h"
#include "shared/thread_assert.h"

#include <utility>

namespace akashi {

PacketRegistry::PacketRegistry() :
    m_owner_thread(QThread::currentThread())
{}

bool PacketRegistry::registerHandler(const PacketSpec &f_spec, PacketHandler f_handler, const QString &f_owner_id)
{
    AKASHI_ASSERT_OWNER_THREAD();
    if (f_spec.header.isEmpty() || !f_handler || m_entries.contains(f_spec.header)) {
        return false;
    }
    m_entries.insert(f_spec.header, Entry{f_spec, std::move(f_handler), f_owner_id});
    return true;
}

void PacketRegistry::unregisterAll(const QString &f_owner_id)
{
    AKASHI_ASSERT_OWNER_THREAD();
    removeOwnedBy(m_entries, f_owner_id);
}

std::optional<PacketSpec> PacketRegistry::spec(const QString &f_header) const
{
    AKASHI_ASSERT_OWNER_THREAD();
    const auto l_iterator = m_entries.constFind(f_header);
    if (l_iterator == m_entries.constEnd()) {
        return std::nullopt;
    }
    return l_iterator.value().spec;
}

PacketHandler PacketRegistry::handler(const QString &f_header) const
{
    AKASHI_ASSERT_OWNER_THREAD();
    return m_entries.value(f_header).handler;
}

} // namespace akashi
