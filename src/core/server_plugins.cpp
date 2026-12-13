#include "core/server_plugins.h"

#include "akashi/server_plugin.h"

namespace akashi {

PluginSetup serverPluginSetup()
{
    PluginSetup l_setup;
    l_setup.features = ServerPluginContext::features();
    // The server marks its own things with these, and would lose them when a
    // plugin of that name stops.
    l_setup.reserved_ids = QStringList{QStringLiteral("core"), QStringLiteral("config"), QStringLiteral("roles"),
                                       QStringLiteral("command"), QStringLiteral("baseline")};
    l_setup.headers_hash = QStringLiteral(AKASHI_HEADERS_HASH);
    l_setup.make_context = [](ServiceRegistry *f_services, const PluginInfo &f_info) -> std::unique_ptr<PluginContext> {
        return std::make_unique<ServerPluginContext>(f_services, f_info);
    };
    return l_setup;
}

QString ServerPluginStarter::serviceId() const { return QStringLiteral("akashi.server-plugins"); }
ServiceVersion ServerPluginStarter::serviceVersion() const { return {1, 0, 0}; }
QString ServerPluginStarter::pluginInterface() const { return QStringLiteral(AkashiServerPlugin_iid); }

bool ServerPluginStarter::addPlugin(QObject *f_plugin, PluginContext &f_context)
{
    auto *l_plugin = qobject_cast<ServerPlugin *>(f_plugin);
    if (!l_plugin || !l_plugin->start(static_cast<ServerPluginContext &>(f_context))) {
        return false;
    }
    m_running.insert(f_context.pluginId(), l_plugin);
    return true;
}

QStringList ServerPluginStarter::removePlugin(const QString &f_plugin_id)
{
    if (ServerPlugin *l_plugin = m_running.take(f_plugin_id)) {
        l_plugin->stop();
    }
    return {};
}

} // namespace akashi
