#pragma once

#include "akashi/plugin_info.h"

#include <QList>
#include <QString>

namespace akashi {

class PluginContext;

// Runs plugins written in one scripting language. The server's
// ScriptHostRegistry gets it from a ScriptHostPlugin.
//
// The host owns everything about its language, including finding its own
// plugin files: what such a file looks like is up to the host. The bundled
// hosts read single script files with a header; see readScriptHeader().
class ScriptHost
{
  public:
    virtual ~ScriptHost() = default;

    // The language this host runs, like "lua" or "python".
    virtual QString runtime() const = 0;

    // Finds this host's plugins in the folder. Called whenever a host
    // starts and before a single plugin starts, so it has to cope with
    // repeated calls. Ids must be unique, and each plugin has to need
    // "script-host.<runtime>" so it starts after its host and stops
    // before it.
    virtual QList<PluginInfo> findPlugins(const QString &f_plugin_dir) = 0;

    // Runs the plugin's script. Everything the script adds goes through the
    // context, which stays valid until stopPlugin() has returned. False when
    // the script failed; stopPlugin() follows in that case too.
    virtual bool startPlugin(PluginContext &f_context, const QString &f_entry_path) = 0;

    // Drops the script. Everything it added is already gone, so nothing can
    // call into it anymore.
    virtual void stopPlugin(const QString &f_plugin_id) = 0;
};

} // namespace akashi
