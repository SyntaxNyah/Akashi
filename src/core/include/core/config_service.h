#pragma once

// Server internals: this can change with any server build. A plugin that
// includes it lists "internals" in its plugin.json and is rebuilt with every
// server.

#include "akashi/service.h"
#include "settings/config_store.h"

namespace akashi {

// The ConfigStore of the settings library as a service, so that others in the
// server can find it.
class ConfigService : public ConfigStore, public Service
{
  public:
    using ConfigStore::ConfigStore;

    QString serviceId() const override { return QStringLiteral("akashi.config"); }
    ServiceVersion serviceVersion() const override { return {1, 0, 0}; }
};

} // namespace akashi
