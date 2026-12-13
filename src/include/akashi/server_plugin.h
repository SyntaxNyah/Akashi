#pragma once

#include "akashi/sdk_version.h"
#include "akashi/server_plugin_context.h"

#include <QObject>
#include <QtPlugin>

namespace akashi {

// A plugin that adds behaviour to the server: commands, filters, jobs,
// reactions to what happens. One that only needs what PluginContext has can
// be a Plugin instead. A plugin that provides one thing the server asks for
// has its own interface: AuthenticatorPlugin, LogWriterPlugin, ScriptHostPlugin.
//
// What plugin.h says about stopping goes for this one too.
class ServerPlugin
{
  public:
    virtual ~ServerPlugin() = default;

    // Adds what the plugin brings. The context stays valid until stop() has
    // returned. False means the plugin cannot run; what it added up to
    // there is removed again.
    virtual bool start(ServerPluginContext &f_context) = 0;

    // Called before anything the plugin added is removed, and not after a
    // start() that returned false.
    virtual void stop() {}
};

} // namespace akashi

#define AkashiServerPlugin_iid "org.akashi.ServerPlugin/" AKASHI_SDK_VERSION
Q_DECLARE_INTERFACE(akashi::ServerPlugin, AkashiServerPlugin_iid)
