#pragma once

#include "akashi/server_plugin.h"

class PlayOncePlugin : public QObject, public akashi::ServerPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID AkashiServerPlugin_iid FILE "plugin.json")
    Q_INTERFACES(akashi::ServerPlugin)

  public:
    bool start(akashi::ServerPluginContext &f_context) override;
};
