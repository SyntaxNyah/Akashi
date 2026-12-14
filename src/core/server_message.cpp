#include "core/server_message.h"

#include "core/server_settings.h"
#include "protocol/ao2/chat.h"

namespace akashi {

Packet serverMessage(const ServerSettings &f_settings, const QString &f_text)
{
    return ao2::ChatToClient{.name = f_settings.nickname(), .message = f_text, .from_server = true}.write();
}

} // namespace akashi
