#include "plugins/script_host_registry.h"

#include "akashi/script_host_plugin.h"

#include <QLoggingCategory>

#include <utility>

Q_DECLARE_LOGGING_CATEGORY(pluginsLibrary)

namespace akashi {

ScriptHostRegistry::ScriptHostRegistry() = default;
ScriptHostRegistry::~ScriptHostRegistry() = default;

bool ScriptHostRegistry::addHost(std::shared_ptr<ScriptHost> f_host, const QString &f_owner_id)
{
    if (!f_host) {
        return false;
    }
    if (hostFor(f_host->runtime())) {
        qCWarning(pluginsLibrary) << "Refused script host from" << f_owner_id << "- another one already runs" << f_host->runtime();
        return false;
    }
    m_entries.append({std::move(f_host), f_owner_id});
    return true;
}

QList<ScriptHost *> ScriptHostRegistry::hosts() const
{
    QList<ScriptHost *> l_hosts;
    for (const Entry &l_entry : m_entries) {
        l_hosts.append(l_entry.host.get());
    }
    return l_hosts;
}

ScriptHost *ScriptHostRegistry::hostFor(const QString &f_runtime) const
{
    for (const Entry &l_entry : m_entries) {
        if (l_entry.host->runtime() == f_runtime) {
            return l_entry.host.get();
        }
    }
    return nullptr;
}

QString ScriptHostRegistry::pluginInterface() const
{
    return QStringLiteral(AkashiScriptHostPlugin_iid);
}

bool ScriptHostRegistry::addPlugin(QObject *f_plugin, PluginContext &f_context)
{
    auto *l_plugin = qobject_cast<ScriptHostPlugin *>(f_plugin);
    return l_plugin && addHost(l_plugin->createScriptHost(f_context), f_context.pluginId());
}

QStringList ScriptHostRegistry::removePlugin(const QString &f_plugin_id)
{
    QStringList l_still_used;
    for (int i = m_entries.size() - 1; i >= 0; --i) {
        if (m_entries.at(i).owner != f_plugin_id) {
            continue;
        }
        const std::weak_ptr<ScriptHost> l_host = m_entries.at(i).host;
        m_entries.removeAt(i);
        if (!l_host.expired()) {
            l_still_used.append(QStringLiteral("its script host"));
        }
    }
    return l_still_used;
}

} // namespace akashi
