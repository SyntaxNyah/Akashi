#pragma once

// Server internals: this can change with any server build. A plugin that
// includes it lists "internals" in its plugin.json and is rebuilt with every
// server.

#include "akashi_core_export.h"
#include "proto/message.h"

#include <QString>
#include <QStringList>

namespace akashi {

// ZZ: a player calls for a moderator, optionally about another player.
class AKASHI_CORE_EXPORT ModcallMessage : public Message
{
  public:
    QString reason;
    int target_id = -1;
};

// MA: a moderator kicks (duration 0) or bans a player from the modcall
// dialog. A duration of -1 bans permanently.
class AKASHI_CORE_EXPORT ModActionMessage : public Message
{
  public:
    int target_id = -1;
    int duration = 0;
    QString reason;
};

// AUTH: a client logs in against the server's single active system;
// field 0 names the system, the rest are its arguments.
class AKASHI_CORE_EXPORT AuthMessage : public Message
{
  public:
    QString system_id;
    QStringList args;
};

} // namespace akashi
