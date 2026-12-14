#include "server_packets/packet_helpers.h"

#include "core/actions.h"
#include "core/client_identity.h"
#include "core/client_person.h"
#include "core/client_versions.h"
#include "core/server_settings.h"
#include "protocol/ao2/moderation.h"

namespace akashi::packets {

void replyWith(ClientIdentity &f_identity, const Outcome &f_outcome)
{
    if (!f_outcome.text.isEmpty()) {
        f_identity.sendServerMessage(f_outcome.text);
    }
}

void turnAway(ClientIdentity &f_identity, const QString &f_reason)
{
    f_identity.sendPacket(ao2::DisconnectToClient{.reason = f_reason}.write());
    f_identity.person().closeConnection();
}

std::optional<QString> refusalFor(const ServerSettings &f_settings, const QString &f_software, const QString &f_version)
{
    // The setting is checked when it is read, so it always makes sense.
    QString l_error;
    return refuseClient(readClientVersions(f_settings.client_versions(), l_error).value_or(QList<ClientVersionRule>()), f_software, f_version);
}

} // namespace akashi::packets
