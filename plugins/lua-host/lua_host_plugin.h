#pragma once

#include "akashi/script_host_plugin.h"

// Brings Lua to the server: every .lua file in plugins/lua with an
// akashi-plugin header is a plugin.
class LuaHostPlugin : public QObject, public akashi::ScriptHostPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID AkashiScriptHostPlugin_iid FILE "plugin.json")
    Q_INTERFACES(akashi::ScriptHostPlugin)

  public:
    std::unique_ptr<akashi::ScriptHost> createScriptHost(akashi::PluginContext &f_context) override;
};
