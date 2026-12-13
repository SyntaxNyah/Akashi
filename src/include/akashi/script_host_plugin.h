#pragma once

#include "akashi/plugin_context.h"
#include "akashi/script_host.h"
#include "akashi/sdk_version.h"

#include <QObject>
#include <QtPlugin>

#include <memory>

namespace akashi {

// A plugin that brings a scripting language. The server's ScriptHostRegistry
// asks it for the ScriptHost and is the only one holding it. Its plugin.json
// offers "script-host.<runtime>".
class ScriptHostPlugin
{
  public:
    virtual ~ScriptHostPlugin() = default;

    // The context stays valid as long as the ScriptHost lives. Null means
    // the plugin cannot run.
    virtual std::unique_ptr<ScriptHost> createScriptHost(PluginContext &f_context) = 0;
};

} // namespace akashi

#define AkashiScriptHostPlugin_iid "org.akashi.ScriptHostPlugin/" AKASHI_SDK_VERSION
Q_DECLARE_INTERFACE(akashi::ScriptHostPlugin, AkashiScriptHostPlugin_iid)
