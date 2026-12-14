#include "core/server_plugins.h"

#include "akashi/authenticator_plugin.h"
#include "akashi/log_writer_plugin.h"
#include "akashi/logging_categories.h"
#include "akashi/server_plugin.h"
#include "core/authenticator_registry.h"
#include "log/log.h"

#include <memory>
#include <utility>

namespace akashi {

// What still has an owner when the server let go of it.
template <typename T>
static QStringList stillUsed(const QList<std::weak_ptr<T>> &f_removed, const QString &f_name)
{
    QStringList l_still_used;
    for (const std::weak_ptr<T> &l_one : f_removed) {
        if (!l_one.expired()) {
            l_still_used.append(f_name);
        }
    }
    return l_still_used;
}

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

QString LoginPluginStarter::serviceId() const { return QStringLiteral("akashi.login-plugins"); }
ServiceVersion LoginPluginStarter::serviceVersion() const { return {1, 0, 0}; }
QString LoginPluginStarter::pluginInterface() const { return QStringLiteral(AkashiAuthenticatorPlugin_iid); }

bool LoginPluginStarter::addPlugin(QObject *f_plugin, PluginContext &f_context)
{
    auto *l_plugin = qobject_cast<AuthenticatorPlugin *>(f_plugin);
    return l_plugin && m_logins.registerAuthenticator(l_plugin->createAuthenticator(static_cast<ServerPluginContext &>(f_context)), f_context.pluginId());
}

QStringList LoginPluginStarter::removePlugin(const QString &f_plugin_id)
{
    const QList<std::weak_ptr<Authenticator>> l_removed = m_logins.systemsOf(f_plugin_id);
    m_logins.unregisterAll(f_plugin_id);
    return stillUsed(l_removed, QStringLiteral("its authentication system"));
}

QString LogPluginStarter::serviceId() const { return QStringLiteral("akashi.log-plugins"); }
ServiceVersion LogPluginStarter::serviceVersion() const { return {1, 0, 0}; }

void LogPluginStarter::setLoggingMode(const QString &f_mode)
{
    m_mode = f_mode.toLower();
    for (Entry &l_entry : m_plugins) {
        applyMode(l_entry);
    }
}

// Creates or drops one plugin's writer to fit the logging setting. False
// when a wanted writer could not be made.
bool LogPluginStarter::applyMode(Entry &f_entry)
{
    const QString l_mode = f_entry.plugin->loggingMode();
    const QString l_id = f_entry.context->pluginId();
    const bool l_wanted = l_mode.isEmpty() || l_mode.toLower() == m_mode;
    if (l_wanted == f_entry.has_writer) {
        return true;
    }
    if (!l_wanted) {
        m_log.removeWriters(l_id);
        f_entry.has_writer = false;
        qCInfo(akashiLog).noquote() << "The logging setting is" << m_mode << "- plugin" << l_id << "stopped writing the log";
        return true;
    }

    std::shared_ptr<LogWriter> l_writer = f_entry.plugin->createLogWriter(*f_entry.context);
    if (!l_writer) {
        qCWarning(akashiLog).noquote() << "Plugin" << l_id << "could not make its log writer";
        return false;
    }
    f_entry.has_writer = m_log.addWriter(std::move(l_writer), l_id);
    if (f_entry.has_writer) {
        qCInfo(akashiLog).noquote() << "Plugin" << l_id << "writes the log";
    }
    return f_entry.has_writer;
}

QString LogPluginStarter::pluginInterface() const
{
    return QStringLiteral(AkashiLogWriterPlugin_iid);
}

bool LogPluginStarter::addPlugin(QObject *f_plugin, PluginContext &f_context)
{
    auto *l_plugin = qobject_cast<LogWriterPlugin *>(f_plugin);
    if (!l_plugin) {
        return false;
    }
    Entry l_entry{l_plugin, static_cast<ServerPluginContext *>(&f_context), false};
    if (!applyMode(l_entry)) {
        return false;
    }
    if (!l_entry.has_writer) {
        qCInfo(akashiLog).noquote() << "Plugin" << f_context.pluginId() << "writes nothing until the logging setting is" << l_plugin->loggingMode();
    }
    m_plugins.insert(f_context.pluginId(), l_entry);
    return true;
}

QStringList LogPluginStarter::removePlugin(const QString &f_plugin_id)
{
    m_plugins.remove(f_plugin_id);
    const QList<std::weak_ptr<LogWriter>> l_removed = m_log.writersOf(f_plugin_id);
    m_log.removeWriters(f_plugin_id);

    return stillUsed(l_removed, QStringLiteral("its log writer"));
}

} // namespace akashi
