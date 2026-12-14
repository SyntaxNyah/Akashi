#include "discord_plugin.h"

#include "akashi/event.h"
#include "akashi/permissions.h"

#include <functional>

bool DiscordPlugin::start(akashi::ServerPluginContext &f_context)
{
    m_context = &f_context;
    const auto l_options = [](const QString &f_title, akashi::SettingKind f_kind = akashi::SettingKind::FromValue) {
        return akashi::SettingOptions{.permission = akashi::permission::settings_plugins, .title = f_title, .icon = QStringLiteral("chat"), .kind = f_kind};
    };
    // Whoever has the address can write to the channel.
    const auto l_address = [](const QString &f_title) {
        return akashi::SettingOptions{.is_secret = true, .title = f_title, .kind = akashi::SettingKind::Url};
    };
    f_context.declareSettings({
        akashi::ConfigEntry(QStringLiteral("webhook_enabled"), false,
                            QStringLiteral("Whether Discord webhooks are enabled at all."), {}, l_options(QStringLiteral("Webhooks"))),
        akashi::ConfigEntry(QStringLiteral("webhook_modcall_enabled"), false,
                            QStringLiteral("Whether modcalls are sent to a webhook."), {}, l_options(QStringLiteral("Modcalls"))),
        akashi::ConfigEntry(QStringLiteral("webhook_modcall_url"), QString(),
                            QStringLiteral("The webhook URL for modcalls."), akashi::emptyOr(akashi::url()), l_address(QStringLiteral("Modcall address"))),
        akashi::ConfigEntry(QStringLiteral("webhook_modcall_content"), QString(),
                            QStringLiteral("Extra text sent with a modcall, for example a role ping."), {}, l_options(QStringLiteral("Extra text"), akashi::SettingKind::LongText)),
        akashi::ConfigEntry(QStringLiteral("webhook_modcall_sendfile"), false,
                            QStringLiteral("Whether the area log is attached to a modcall."), {}, l_options(QStringLiteral("Attach the log"))),
        akashi::ConfigEntry(QStringLiteral("webhook_ban_enabled"), false,
                            QStringLiteral("Whether bans are sent to a webhook."), {}, l_options(QStringLiteral("Bans"))),
        akashi::ConfigEntry(QStringLiteral("webhook_ban_url"), QString(),
                            QStringLiteral("The webhook URL for bans."), akashi::emptyOr(akashi::url()), l_address(QStringLiteral("Ban address"))),
        akashi::ConfigEntry(QStringLiteral("webhook_color"), QStringLiteral("13312842"),
                            QStringLiteral("The color of webhook messages."), akashi::emptyOr(akashi::inRange(0, 16777215)), l_options(QStringLiteral("Color"), akashi::SettingKind::Color)),
    });

    f_context.addObserver(akashi::ModcallEvent::id, 0, std::bind_front(&DiscordPlugin::postModcall, this));
    f_context.addObserver(akashi::BanIssuedEvent::id, 0, std::bind_front(&DiscordPlugin::postBan, this));
    return true;
}

// The values are the properties of the event struct.
void DiscordPlugin::postModcall(const akashi::ActionInfo &f_event)
{
    if (!m_context->setting<bool>(QStringLiteral("webhook_enabled")) ||
        !m_context->setting<bool>(QStringLiteral("webhook_modcall_enabled"))) {
        return;
    }

    const QVariantMap &e = f_event.values;
    const akashi::Actor &l_who = f_event.actor;
    const QString l_area_name = e.value(QStringLiteral("area_name")).toString();

    akashi::DiscordMessage l_message;
    const QString l_content = m_context->setting<QString>(QStringLiteral("webhook_modcall_content"));
    if (!l_content.isEmpty())
        l_message.setContent(l_content);
    l_message.setRequestUrl(m_context->setting<QString>(QStringLiteral("webhook_modcall_url")))
        .beginEmbed()
        .setEmbedColor(m_context->setting<QString>(QStringLiteral("webhook_color")))
        .setEmbedTitle(QStringLiteral("[%1]%2 filed a modcall in %3")
                           .arg(QString::number(l_who.client_session_id),
                                l_who.ooc_name.isEmpty() ? l_who.character : l_who.ooc_name,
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

void DiscordPlugin::postBan(const akashi::ActionInfo &f_event)
{
    if (!m_context->setting<bool>(QStringLiteral("webhook_enabled")) ||
        !m_context->setting<bool>(QStringLiteral("webhook_ban_enabled"))) {
        return;
    }

    const QVariantMap &e = f_event.values;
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
