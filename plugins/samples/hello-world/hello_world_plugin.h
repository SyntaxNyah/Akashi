#pragma once

#include "akashi/plugin.h"

class HelloWorldPlugin : public QObject, public akashi::Plugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID AkashiPlugin_iid FILE "plugin.json")
    Q_INTERFACES(akashi::Plugin)

  public:
    bool start(akashi::PluginContext &f_context) override;

  private:
    static void cmdHello(akashi::CommandContext &f_context);
};
