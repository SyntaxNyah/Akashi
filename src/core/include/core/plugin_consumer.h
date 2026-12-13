#pragma once

// Server internals: this can change with any server build. A plugin that
// includes it lists "internals" in its plugin.json and is rebuilt with every
// server.

#include <QString>
#include <QStringList>

class QObject;

namespace akashi {

class PluginContext;

// A part of the server that takes plugins of one kind, like the login
// registry takes AuthenticatorPlugin. PluginManager finds every service that
// is one and hands it the plugins with its interface.
class PluginConsumer
{
  public:
    virtual ~PluginConsumer() = default;

    // The interface id of the plugins it takes.
    virtual QString pluginInterface() const = 0;

    // Gets what the plugin provides. The plugin object and its context stay
    // valid until removePlugin() has returned. False means the plugin cannot
    // run.
    virtual bool addPlugin(QObject *f_plugin, PluginContext &f_context) = 0;

    // Lets go of everything from the plugin. Returns what somebody still
    // holds on to, in words for the log.
    virtual QStringList removePlugin(const QString &f_plugin_id) = 0;
};

} // namespace akashi
