#pragma once

// Server internals: this can change with any server build. A plugin that
// includes it lists "internals" in its plugin.json and is rebuilt with every
// server.

#include "akashi_core_export.h"

namespace akashi {

// The dialect-free form of a packet. Concrete packets derive from this,
// for example an IcMessage. Codecs decode into it and handlers act on it.
class AKASHI_CORE_EXPORT Message
{
  public:
    virtual ~Message() = default;
};

} // namespace akashi
