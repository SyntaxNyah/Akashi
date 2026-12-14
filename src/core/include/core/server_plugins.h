#pragma once

// Server internals: this can change with any server build. A plugin that
// includes it lists "internals" in its plugin.json and is rebuilt with every
// server.

#include "akashi/service.h"
#include "akashi_core_export.h"
#include "plugins/plugin_consumer.h"
#include "plugins/plugin_manager.h"

#include <QHash>
#include <QString>
#include <QStringList>

namespace akashi {

class AuthenticatorRegistry;
class Log;
class LogWriterPlugin;
class ServerPlugin;
class ServerPluginContext;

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

// Gets the way to log in from plugins of type AuthenticatorPlugin.
class AKASHI_CORE_EXPORT LoginPluginStarter : public Service, public PluginConsumer
{
  public:
    explicit LoginPluginStarter(AuthenticatorRegistry &f_logins) :
        m_logins(f_logins) {}

    QString serviceId() const override;
    ServiceVersion serviceVersion() const override;

    QString pluginInterface() const override;
    bool addPlugin(QObject *f_plugin, PluginContext &f_context) override;
    QStringList removePlugin(const QString &f_plugin_id) override;

  private:
    AuthenticatorRegistry &m_logins;
};

// Gets writers for the log from plugins of type LogWriterPlugin. There is only
// one while the logging setting names its mode.
class AKASHI_CORE_EXPORT LogPluginStarter : public Service, public PluginConsumer
{
  public:
    LogPluginStarter(Log &f_log, const QString &f_mode) :
        m_log(f_log),
        m_mode(f_mode.toLower()) {}

    QString serviceId() const override;
    ServiceVersion serviceVersion() const override;

    // Creates and drops writers as needed.
    void setLoggingMode(const QString &f_mode);

    QString pluginInterface() const override;
    bool addPlugin(QObject *f_plugin, PluginContext &f_context) override;
    QStringList removePlugin(const QString &f_plugin_id) override;

  private:
    struct Entry
    {
        LogWriterPlugin *plugin = nullptr;
        ServerPluginContext *context = nullptr;
        bool has_writer = false;
    };

    bool applyMode(Entry &f_entry);

    Log &m_log;
    QString m_mode;
    QHash<QString, Entry> m_plugins;
};

} // namespace akashi
