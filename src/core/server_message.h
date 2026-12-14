#pragma once

#include "akashi_core_export.h"
#include "protocol/packet.h"

#include <QString>

class ServerSettings;

namespace akashi {

// What the server itself says out of character.
AKASHI_CORE_EXPORT Packet serverMessage(const ServerSettings &f_settings, const QString &f_text);

} // namespace akashi
