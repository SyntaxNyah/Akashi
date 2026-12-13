#pragma once

// Server internals: this can change with any server build. A plugin that
// includes it lists "internals" in its plugin.json and is rebuilt with every
// server.

#include "akashi/service.h"
#include "akashi_core_export.h"
#include "plugins/plugin_consumer.h"
#include "plugins/plugin_manager.h"

#include <QHash>

namespace akashi {

class ServerPlugin;

// What PluginManager has to know about this server. Every plugin gets a
// ServerPluginContext.
AKASHI_CORE_EXPORT PluginSetup serverPluginSetup();

// Starts and stops plugins of type ServerPlugin.
class AKASHI_CORE_EXPORT ServerPluginStarter : public Service, public PluginConsumer
{
  public:
    QString serviceId() const override;
    ServiceVersion serviceVersion() const override;

    QString pluginInterface() const override;
    bool addPlugin(QObject *f_plugin, PluginContext &f_context) override;
    QStringList removePlugin(const QString &f_plugin_id) override;

  private:
    QHash<QString, ServerPlugin *> m_running;
};

} // namespace akashi
