#pragma once

#include "akashi/plugin_context.h"
#include "akashi/sdk_version.h"

#include <QObject>
#include <QtPlugin>

namespace akashi {

// A plugin that gets along with what every program has; see PluginContext. It
// can be built for each program that uses this library. A program can have
// kinds of its own, like the server's ServerPlugin, which gets to see more.
//
// The id and version come from plugin.json alone.
//
// The program really unloads a plugin's code when the plugin stops, so nothing
// may point into it afterwards. Everything added through the context is
// removed for the plugin. What is left to the plugin, in stop() or its
// destructor at the latest:
//
// - Stop and join its threads, and drop the services of other plugins.
// - Connect signals with one of its own objects as the context, so the
//   connection ends with that object.
// - Keep its own types out of Qt's type registry: no qRegisterMetaType, and
//   no queued signals that carry them. Post a lambda instead.
// - Leave the ""_s and ""_ba literals alone; see plugin_strings.h.
//
// Leftovers that can be detected keep the library in memory and are named
// in the log.
class Plugin
{
  public:
    virtual ~Plugin() = default;

    // Adds what the plugin brings. The context stays valid until stop() has
    // returned. False means the plugin cannot run; what it added up to
    // there is removed again.
    virtual bool start(PluginContext &f_context) = 0;

    // Called before anything the plugin added is removed, and not after a
    // start() that returned false.
    virtual void stop() {}
};

} // namespace akashi

#define AkashiPlugin_iid "org.akashi.Plugin/" AKASHI_SDK_VERSION
Q_DECLARE_INTERFACE(akashi::Plugin, AkashiPlugin_iid)
