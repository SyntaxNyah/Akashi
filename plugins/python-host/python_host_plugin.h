#pragma once

#include "akashi/script_host_plugin.h"

// Brings Python to the server: every .py file in plugins/python with an
// akashi-plugin header is a plugin.
class PythonHostPlugin : public QObject, public akashi::ScriptHostPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID AkashiScriptHostPlugin_iid FILE "plugin.json")
    Q_INTERFACES(akashi::ScriptHostPlugin)

  public:
    std::unique_ptr<akashi::ScriptHost> createScriptHost(akashi::PluginContext &f_context) override;
};
