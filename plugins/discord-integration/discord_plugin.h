#pragma once

#include "akashi/plugin.h"

// Posts modcalls and bans to Discord webhooks.
class DiscordPlugin : public QObject, public akashi::Plugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID AkashiPlugin_iid FILE "plugin.json")
    Q_INTERFACES(akashi::Plugin)

  public:
    bool start(akashi::PluginContext &f_context) override;

  private:
    void postModcall(const akashi::RuleContext &f_event);
    void postBan(const akashi::RuleContext &f_event);

    akashi::PluginContext *m_context = nullptr;
};
