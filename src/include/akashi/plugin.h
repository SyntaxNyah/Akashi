#pragma once

#include "akashi/service.h"

#include <QObject>
#include <QString>

namespace akashi {

class ServiceRegistry;

// Akashi really unloads a plugin's code when the plugin stops, so nothing
// may point into it afterwards. Everything registered with a core registry
// under the plugin's id is removed for it. What is left to the plugin, in
// shutdown() at the latest:
//
// - Stop and join its threads, and drop the services it resolved.
// - Connect signals with one of its own objects as the context, so the
//   connection ends with that object.
// - Keep its own types out of Qt's type registry: no qRegisterMetaType, and
//   no queued signals that carry them. Post a lambda instead.
// - Leave the ""_s and ""_ba literals alone; see plugin_strings.h.
//
// Leftovers the server can detect keep the library in memory and are named
// in the log.
class IPlugin
{
  public:
    virtual ~IPlugin() = default;

    virtual QString id() const = 0;
    virtual ServiceVersion pluginVersion() const = 0;

    virtual bool load(ServiceRegistry &services) = 0;
    virtual bool init(ServiceRegistry &services)
    {
        Q_UNUSED(services);
        return true;
    }
    virtual void started(ServiceRegistry &services) { Q_UNUSED(services); }
    virtual void shutdown(ServiceRegistry &services) = 0;
};

} // namespace akashi

#define AkashiPlugin_iid "org.akashi.IPlugin/1"
Q_DECLARE_INTERFACE(akashi::IPlugin, AkashiPlugin_iid)
