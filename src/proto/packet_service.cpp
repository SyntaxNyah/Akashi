#include "proto/packet_service.h"

namespace akashi {

QString PacketService::serviceId() const
{
    return QStringLiteral("akashi.packets");
}

ServiceVersion PacketService::serviceVersion() const
{
    return ServiceVersion{1, 0, 0};
}

void PacketService::unregisterAll(const QString &f_owner_id)
{
    m_handlers.unregisterAll(f_owner_id);
    m_codecs.unregisterAll(f_owner_id);
    m_outbound_interceptors.unregisterAll(f_owner_id);
}

PacketRegistry &PacketService::handlers()
{
    return m_handlers;
}

PacketCodecRegistry &PacketService::codecs()
{
    return m_codecs;
}

PacketInterceptors &PacketService::outboundInterceptors()
{
    return m_outbound_interceptors;
}

} // namespace akashi
