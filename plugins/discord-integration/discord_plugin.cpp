#include "discord_plugin.h"

#include "akashi/event.h"

#include <functional>

bool DiscordPlugin::start(akashi::ServerPluginContext &f_context)
{
    m_context = &f_context;
    f_context.declareSettings({
        akashi::ConfigEntry(QStringLiteral("webhook_enabled"), false,
                            QStringLiteral("Whether Discord webhooks are enabled at all.")),
        akashi::ConfigEntry(QStringLiteral("webhook_modcall_enabled"), false,
                            QStringLiteral("Whether modcalls are sent to a webhook.")),
        akashi::ConfigEntry(QStringLiteral("webhook_modcall_url"), QString(),
                            QStringLiteral("The webhook URL for modcalls."), akashi::emptyOr(akashi::url())),
        akashi::ConfigEntry(QStringLiteral("webhook_modcall_content"), QString(),
                            QStringLiteral("Extra text sent with a modcall, for example a role ping.")),
        akashi::ConfigEntry(QStringLiteral("webhook_modcall_sendfile"), false,
                            QStringLiteral("Whether the area log is attached to a modcall.")),
        akashi::ConfigEntry(QStringLiteral("webhook_ban_enabled"), false,
                            QStringLiteral("Whether bans are sent to a webhook.")),
        akashi::ConfigEntry(QStringLiteral("webhook_ban_url"), QString(),
                            QStringLiteral("The webhook URL for bans."), akashi::emptyOr(akashi::url())),
        akashi::ConfigEntry(QStringLiteral("webhook_color"), QStringLiteral("13312842"),
                            QStringLiteral("The color of webhook messages, as a decimal color code."), akashi::emptyOr(akashi::inRange(0, 16777215))),
    });

    f_context.addObserver(akashi::ModcallEvent::id, 0, std::bind_front(&DiscordPlugin::postModcall, this));
    f_context.addObserver(akashi::BanIssuedEvent::id, 0, std::bind_front(&DiscordPlugin::postBan, this));
    return true;
}

// The payload keys are the fields of the event struct.
void DiscordPlugin::postModcall(const akashi::RuleContext &f_event)
{
    if (!m_context->setting<bool>(QStringLiteral("webhook_enabled")) ||
        !m_context->setting<bool>(QStringLiteral("webhook_modcall_enabled"))) {
        return;
    }

    const QVariantMap &e = f_event.payload;
    const QString l_ooc_name = e.value(QStringLiteral("ooc_name")).toString();
    const QString l_area_name = e.value(QStringLiteral("area_name")).toString();

    akashi::DiscordMessage l_message;
    const QString l_content = m_context->setting<QString>(QStringLiteral("webhook_modcall_content"));
    if (!l_content.isEmpty())
        l_message.setContent(l_content);
    l_message.setRequestUrl(m_context->setting<QString>(QStringLiteral("webhook_modcall_url")))
        .beginEmbed()
        .setEmbedColor(m_context->setting<QString>(QStringLiteral("webhook_color")))
        .setEmbedTitle(QStringLiteral("[%1]%2 filed a modcall in %3")
                           .arg(e.value(QStringLiteral("client_session_id")).toString(),
                                l_ooc_name.isEmpty() ? e.value(QStringLiteral("char_name")).toString() : l_ooc_name,
                                l_area_name))
        .setEmbedDescription(e.value(QStringLiteral("reason")).toString())
        .endEmbed();

    // With sendfile on, the area log rides along in one multipart
    // post; without it, the message goes out on its own.
    if (m_context->setting<bool>(QStringLiteral("webhook_modcall_sendfile"))) {
        const QString l_text = m_context->recentLog(l_area_name).join(QLatin1Char('\n'));
        if (!l_text.isEmpty()) {
            akashi::DiscordMultipartMessage l_multipart;
            l_multipart.setRequestUrl(l_message.requestUrl())
                .addPart(l_text.toUtf8(), QStringLiteral("file"), QStringLiteral("log.txt"),
                         QStringLiteral("text/plain"), QStringLiteral("utf-8"))
                .setPayloadJson(l_message.toJson());
            m_context->postToDiscord(l_multipart);
            return;
        }
    }
    m_context->postToDiscord(l_message);
}

void DiscordPlugin::postBan(const akashi::RuleContext &f_event)
{
    if (!m_context->setting<bool>(QStringLiteral("webhook_enabled")) ||
        !m_context->setting<bool>(QStringLiteral("webhook_ban_enabled"))) {
        return;
    }

    const QVariantMap &e = f_event.payload;
    akashi::DiscordMessage l_message;
    l_message.setRequestUrl(m_context->setting<QString>(QStringLiteral("webhook_ban_url")))
        .beginEmbed()
        .setEmbedColor(m_context->setting<QString>(QStringLiteral("webhook_color")))
        .setEmbedTitle(QStringLiteral("Ban issued by ") + e.value(QStringLiteral("moderator")).toString())
        .addEmbedField(QStringLiteral("IPID"), e.value(QStringLiteral("target_ipid")).toString(), true)
        .addEmbedField(QStringLiteral("Ban ID"), e.value(QStringLiteral("ban_id")).toString(), true)
        .addEmbedField(QStringLiteral("Banned until"), e.value(QStringLiteral("duration")).toString(), true)
        .addEmbedField(QStringLiteral("Reason"), e.value(QStringLiteral("reason")).toString())
        .endEmbed();
    m_context->postToDiscord(l_message);
}
