#pragma once

#include "akashi/server_plugin.h"
#include "modbot_rules.h"

#include <memory>

namespace akashi::modbot {
class Worker;
}

// The automated moderator: a fast pre-echo screen on the main loop, deep
// analysis on its own worker thread behind a bounded queue, and verdicts
// that act as the server itself: no role or permission limits it.
class ModbotPlugin : public QObject, public akashi::ServerPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID AkashiServerPlugin_iid FILE "plugin.json")
    Q_INTERFACES(akashi::ServerPlugin)

  public:
    ModbotPlugin();
    ~ModbotPlugin() override;

    bool start(akashi::ServerPluginContext &f_context) override;
    void stop() override;

  private Q_SLOTS:
    void onVerdict(const akashi::modbot::Verdict &f_verdict);

  private:
    // The inline screen; must stay fast, it runs on the main loop for
    // every message before anyone else hears it.
    std::optional<QString> screenMessage(const QString &f_text, const akashi::TextFilterContext &f_context);

    void observeChatMessage(akashi::modbot::Event::Kind f_kind, const akashi::RuleContext &f_context);
    void observeModcall(const akashi::RuleContext &f_context);
    void observeModeration(akashi::modbot::Event::Kind f_kind, const akashi::RuleContext &f_context);

    // True for people the bot leaves alone: logged-in moderators.
    bool isExempt(int f_client_session_id) const;
    void enqueue(akashi::modbot::Event f_event);
    void notifyModerators(const QString &f_text);
    void warnPlayer(const akashi::modbot::Verdict &f_verdict, const QString &f_text);
    void logAction(const QString &f_ipid, const QString &f_text);

    akashi::modbot::Config m_rules_config;
    bool m_notify_moderators = true;
    bool m_exempt_authenticated = true;

    akashi::ServerPluginContext *m_context = nullptr;
    std::unique_ptr<akashi::modbot::Worker> m_worker;
};
