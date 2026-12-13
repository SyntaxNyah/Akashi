#pragma once

#include "akashi/server_plugin.h"

// Posts modcalls and bans to Discord webhooks.
class DiscordPlugin : public QObject, public akashi::ServerPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID AkashiServerPlugin_iid FILE "plugin.json")
    Q_INTERFACES(akashi::ServerPlugin)

  public:
    bool start(akashi::ServerPluginContext &f_context) override;

  private:
    void postModcall(const akashi::RuleContext &f_event);
    void postBan(const akashi::RuleContext &f_event);

    akashi::ServerPluginContext *m_context = nullptr;
};
