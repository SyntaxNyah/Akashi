#pragma once

// Server internals: this can change with any server build. A plugin that
// includes it lists "internals" in its plugin.json and is rebuilt with every
// server.

#include <QString>

namespace akashi {

// A registry whose entries belong to whoever added them. Every service that
// takes things from plugins derives from this too: ServiceRegistry finds
// them by it when a plugin stops, so a new registry is swept without being
// added to any list.
class OwnedRegistry
{
  public:
    virtual ~OwnedRegistry() = default;

    // Removes everything the owner added. Afterwards nothing here may point
    // into the owner's code.
    virtual void unregisterAll(const QString &f_owner_id) = 0;
};

} // namespace akashi
