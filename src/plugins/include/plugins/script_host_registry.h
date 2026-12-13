#pragma once

#include "akashi/library_export.h"
#include "plugins/plugin_consumer.h"

#include <QList>
#include <QString>

#include <memory>

namespace akashi {

class ScriptHost;

// The scripting languages the server can run right now. PluginManager owns
// it and asks the hosts for their plugins.
class AKASHI_LIBRARY_EXPORT ScriptHostRegistry : public PluginConsumer
{
  public:
    ScriptHostRegistry();
    ~ScriptHostRegistry() override;

    // One host per language; a second one is refused.
    bool addHost(std::shared_ptr<ScriptHost> f_host, const QString &f_owner_id);

    QList<ScriptHost *> hosts() const;
    ScriptHost *hostFor(const QString &f_runtime) const;

    QString pluginInterface() const override;
    bool addPlugin(QObject *f_plugin, PluginContext &f_context) override;
    QStringList removePlugin(const QString &f_plugin_id) override;

  private:
    struct Entry
    {
        std::shared_ptr<ScriptHost> host;
        QString owner;
    };

    QList<Entry> m_entries;
};

} // namespace akashi
