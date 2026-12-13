#include "packets/packet_interceptors.h"

#include "shared/owned_registry.h"

#include <utility>

namespace akashi {

bool PacketInterceptors::registerInterceptor(const QString &f_header, int f_order, Interceptor f_fn,
                                             const QString &f_owner_id)
{
    if (!f_fn) {
        return false;
    }
    insertByOrder(m_entries, {f_header, f_order, std::move(f_fn), f_owner_id});
    return true;
}

void PacketInterceptors::unregisterAll(const QString &f_owner_id)
{
    removeOwnedBy(m_entries, f_owner_id);
}

bool PacketInterceptors::intercept(Packet &f_packet, PacketContext &f_context) const
{
    // Iterate a snapshot so an interceptor may unregister its own owner
    // mid-flight; a removal takes effect from the next packet on.
    const QList<Entry> l_entries = m_entries;
    for (const Entry &l_entry : l_entries) {
        if (!l_entry.header.isEmpty() && l_entry.header != f_packet.header()) {
            continue;
        }
        if (l_entry.fn(f_packet, f_context) == Verdict::Drop) {
            return false;
        }
    }
    return true;
}

} // namespace akashi
