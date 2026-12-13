#include "packets/ic.h"

#include "akashi/permissions.h"
#include "packets/packet_registry.h"
#include "protocol/ao2/ic.h"
#include "protocol/ao2/names.h"

namespace akashi {

namespace {

class IcHandler : public PacketHandler
{
  public:
    void handle(const Packet &f_packet, PacketContext &f_context) const override
    {
        const auto l_message = ao2::IcToServer::read(f_packet);
        // The sender can only speak as its own character.
        if (l_message && l_message->char_id == f_context.characterId()) {
            f_context.sayIc(*l_message);
        }
    }
};

} // namespace

void registerIcPackets(PacketRegistry &f_handlers)
{
    const QString l_owner = QStringLiteral("core");

    f_handlers.registerHandler({ao2::HEADER_MS, permission::user}, std::make_shared<IcHandler>(), l_owner);
}

} // namespace akashi
