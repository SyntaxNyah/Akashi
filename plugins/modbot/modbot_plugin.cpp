#include "modbot_plugin.h"

#include "akashi/event.h"
#include "akashi/logging_categories.h"
#include "akashi/sanctions.h"
#include "modbot_worker.h"

#include <QDateTime>

#include <functional>
#include <utility>

using akashi::modbot::Event;
using akashi::modbot::Verdict;

// Who records, logs and events name for what the bot does.
static const QString s_name = QStringLiteral("modbot");

ModbotPlugin::ModbotPlugin() = default;
ModbotPlugin::~ModbotPlugin() = default;

bool ModbotPlugin::start(akashi::ServerPluginContext &f_context)
{
    m_context = &f_context;
    f_context.declareSettings({
        akashi::ConfigEntry(QStringLiteral("enabled"), false,
                            QStringLiteral("Whether the automated moderator runs at all.")),
        akashi::ConfigEntry(QStringLiteral("screen_patterns"), QString(),
                            QStringLiteral("Comma-separated regular expressions; a message matching one never reaches other players.")),
        akashi::ConfigEntry(QStringLiteral("flood_messages"), 8,
                            QStringLiteral("Messages inside the flood window that count as a flood; 0 turns the rule off."), akashi::atLeast(0)),
        akashi::ConfigEntry(QStringLiteral("flood_seconds"), 5,
                            QStringLiteral("The flood window, in seconds."), akashi::atLeast(1)),
        akashi::ConfigEntry(QStringLiteral("repeat_messages"), 4,
                            QStringLiteral("Saying the same line this many times in a row counts as spam; 0 turns the rule off."), akashi::atLeast(0)),
        akashi::ConfigEntry(QStringLiteral("strike_screen_drops"), 3,
                            QStringLiteral("Screened messages inside the strike window that earn a verdict; 0 turns the rule off."), akashi::atLeast(0)),
        akashi::ConfigEntry(QStringLiteral("strike_window_seconds"), 60,
                            QStringLiteral("The screen-strike window, in seconds."), akashi::atLeast(1)),
        akashi::ConfigEntry(QStringLiteral("modcall_flood_count"), 3,
                            QStringLiteral("Modcalls inside the window that earn a warning; 0 turns the rule off."), akashi::atLeast(0)),
        akashi::ConfigEntry(QStringLiteral("modcall_flood_seconds"), 30,
                            QStringLiteral("The modcall window, in seconds."), akashi::atLeast(1)),
        akashi::ConfigEntry(QStringLiteral("mute_minutes"), 5,
                            QStringLiteral("The first mute length, in minutes."), akashi::atLeast(1)),
        akashi::ConfigEntry(QStringLiteral("mute_minutes_repeat"), 30,
                            QStringLiteral("The repeat-offender mute length, in minutes."), akashi::atLeast(1)),
        akashi::ConfigEntry(QStringLiteral("kick_after_incidents"), 4,
                            QStringLiteral("The incident count at which a verdict becomes a kick."), akashi::atLeast(1)),
        akashi::ConfigEntry(QStringLiteral("notify_moderators"), true,
                            QStringLiteral("Whether logged-in moderators are told about the bot's actions.")),
        akashi::ConfigEntry(QStringLiteral("exempt_authenticated"), true,
                            QStringLiteral("Whether logged-in moderators are exempt from the bot entirely.")),
    });

    if (!f_context.setting<bool>(QStringLiteral("enabled"))) {
        qCInfo(akashiPlugins) << "modbot: disabled by configuration";
        return true;
    }

    const QStringList l_patterns = f_context.setting<QString>(QStringLiteral("screen_patterns")).split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (const QString &l_pattern : l_patterns) {
        const QRegularExpression l_re(l_pattern.trimmed(), QRegularExpression::CaseInsensitiveOption);
        if (!l_re.isValid()) {
            qCWarning(akashiPlugins) << "modbot: ignoring invalid screen pattern:" << l_pattern.trimmed();
            continue;
        }
        m_rules_config.screen_patterns.append(l_re);
    }
    m_rules_config.flood_messages = f_context.setting<int>(QStringLiteral("flood_messages"));
    m_rules_config.flood_seconds = f_context.setting<int>(QStringLiteral("flood_seconds"));
    m_rules_config.repeat_messages = f_context.setting<int>(QStringLiteral("repeat_messages"));
    m_rules_config.strike_screen_drops = f_context.setting<int>(QStringLiteral("strike_screen_drops"));
    m_rules_config.strike_window_seconds = f_context.setting<int>(QStringLiteral("strike_window_seconds"));
    m_rules_config.modcall_flood_count = f_context.setting<int>(QStringLiteral("modcall_flood_count"));
    m_rules_config.modcall_flood_seconds = f_context.setting<int>(QStringLiteral("modcall_flood_seconds"));
    m_rules_config.mute_minutes = f_context.setting<int>(QStringLiteral("mute_minutes"));
    m_rules_config.mute_minutes_repeat = f_context.setting<int>(QStringLiteral("mute_minutes_repeat"));
    m_rules_config.kick_after_incidents = f_context.setting<int>(QStringLiteral("kick_after_incidents"));
    m_notify_moderators = f_context.setting<bool>(QStringLiteral("notify_moderators"));
    m_exempt_authenticated = f_context.setting<bool>(QStringLiteral("exempt_authenticated"));

    f_context.addLogTemplate(QStringLiteral("modbot"), QStringLiteral("[{timestamp}][MODBOT][{target_ipid}]: {message}"));

    // The pre-echo screen runs before every other filter, so screened
    // content never reaches the word filter, let alone another player.
    f_context.addTextFilter(QStringLiteral("modbot-screen"), 10,
                            akashi::ContextTextFilterFn(std::bind_front(&ModbotPlugin::screenMessage, this)),
                            true, {akashi::TextChannel::Ic, akashi::TextChannel::Ooc});

    // Everything else is analysis: committed facts stream to the worker.
    f_context.addObserver(akashi::IcMessageEvent::id, 0, std::bind_front(&ModbotPlugin::observeChatMessage, this, Event::Kind::IcMessage));
    f_context.addObserver(akashi::OocMessageEvent::id, 0, std::bind_front(&ModbotPlugin::observeChatMessage, this, Event::Kind::OocMessage));
    // Global chat, adverts, PMs and CM area-broadcasts leave the sender's
    // area outside the ooc event; count them toward the same flood window.
    f_context.addObserver(akashi::GlobalMessageEvent::id, 0, std::bind_front(&ModbotPlugin::observeChatMessage, this, Event::Kind::OocMessage));
    f_context.addObserver(akashi::ModcallEvent::id, 0, std::bind_front(&ModbotPlugin::observeModcall, this));
    f_context.addObserver(akashi::BanIssuedEvent::id, 0, std::bind_front(&ModbotPlugin::observeModeration, this, Event::Kind::BanIssued));
    f_context.addObserver(akashi::KickIssuedEvent::id, 0, std::bind_front(&ModbotPlugin::observeModeration, this, Event::Kind::KickIssued));

    // The incident store is the bot's own file; the worker opens its own
    // connection to it, since a Qt SQL connection must stay on one thread.
    m_worker = std::make_unique<akashi::modbot::Worker>(m_rules_config, f_context.database().databaseName());
    // Hops to the main thread inside a lambda, not as a queued signal: that
    // would register Verdict with Qt, which then points into this library
    // for good and keeps it from being unloaded.
    connect(
        m_worker.get(), &akashi::modbot::Worker::verdictReady, this, [this](const Verdict &f_verdict) {
            QMetaObject::invokeMethod(
                this, [this, f_verdict] { onVerdict(f_verdict); }, Qt::QueuedConnection);
        },
        Qt::DirectConnection);
    m_worker->start();

    qCInfo(akashiPlugins) << "modbot: watching with" << m_rules_config.screen_patterns.size()
                          << "screen pattern(s)";
    return true;
}

void ModbotPlugin::stop()
{
    if (m_worker) {
        m_worker->stop();
        m_worker.reset();
    }
}

bool ModbotPlugin::isExempt(int f_client_session_id) const
{
    if (!m_exempt_authenticated) {
        return false;
    }
    const auto l_player = m_context->player(f_client_session_id);
    return l_player && l_player->isAuthenticated();
}

std::optional<QString> ModbotPlugin::screenMessage(const QString &f_text, const akashi::TextFilterContext &f_context)
{
    if (m_rules_config.screen_patterns.isEmpty() || isExempt(f_context.client_session_id)) {
        return f_text;
    }
    for (const QRegularExpression &l_pattern : std::as_const(m_rules_config.screen_patterns)) {
        if (l_pattern.match(f_text).hasMatch()) {
            Event l_event;
            l_event.kind = Event::Kind::ScreenDrop;
            l_event.epoch = QDateTime::currentSecsSinceEpoch();
            l_event.client_session_id = f_context.client_session_id;
            l_event.ipid = f_context.ipid;
            l_event.message = f_text;
            enqueue(l_event);
            return std::nullopt;
        }
    }
    return f_text;
}

void ModbotPlugin::observeChatMessage(Event::Kind f_kind, const akashi::RuleContext &f_context)
{
    if (isExempt(f_context.client_session_id)) {
        return;
    }
    Event l_event;
    l_event.kind = f_kind;
    l_event.epoch = QDateTime::currentSecsSinceEpoch();
    l_event.client_session_id = f_context.client_session_id;
    l_event.character = f_context.payload.value(QStringLiteral("char_name")).toString();
    l_event.ooc_name = f_context.payload.value(QStringLiteral("ooc_name")).toString();
    l_event.message = f_context.payload.value(QStringLiteral("message")).toString();
    // The payload carries no ipid; the main thread resolves it here, at
    // enqueue time, so the worker never has to touch the directory.
    if (const auto l_player = m_context->player(f_context.client_session_id)) {
        l_event.ipid = l_player->ipid();
    }
    enqueue(l_event);
}

void ModbotPlugin::observeModcall(const akashi::RuleContext &f_context)
{
    if (isExempt(f_context.client_session_id)) {
        return;
    }
    Event l_event;
    l_event.kind = Event::Kind::Modcall;
    l_event.epoch = QDateTime::currentSecsSinceEpoch();
    l_event.client_session_id = f_context.client_session_id;
    l_event.ipid = f_context.payload.value(QStringLiteral("ipid")).toString();
    l_event.character = f_context.payload.value(QStringLiteral("char_name")).toString();
    l_event.ooc_name = f_context.payload.value(QStringLiteral("ooc_name")).toString();
    l_event.area_name = f_context.payload.value(QStringLiteral("area_name")).toString();
    l_event.message = f_context.payload.value(QStringLiteral("reason")).toString();
    enqueue(l_event);
}

void ModbotPlugin::observeModeration(Event::Kind f_kind, const akashi::RuleContext &f_context)
{
    // The bot's own kicks are in its history already.
    if (f_context.payload.value(QStringLiteral("moderator")).toString() == s_name) {
        return;
    }
    Event l_event;
    l_event.kind = f_kind;
    l_event.epoch = QDateTime::currentSecsSinceEpoch();
    l_event.ipid = f_context.payload.value(QStringLiteral("target_ipid")).toString();
    l_event.message = f_context.payload.value(QStringLiteral("reason")).toString();
    enqueue(l_event);
}

void ModbotPlugin::enqueue(Event f_event)
{
    if (!m_worker) {
        return;
    }
    if (!m_worker->queue().enqueue(f_event)) {
        // Overload costs the bot context, never costs players latency -
        // and one line announces the outage instead of one per drop.
        if (m_worker->queue().droppedCount() == 1) {
            qCWarning(akashiPlugins) << "modbot: analysis queue full, dropping oldest events";
        }
    }
}

void ModbotPlugin::notifyModerators(const QString &f_text)
{
    if (!m_notify_moderators) {
        return;
    }
    QList<akashi::TargetPlayer> l_players = m_context->players();
    for (akashi::TargetPlayer &l_player : l_players) {
        if (l_player.isAuthenticated()) {
            l_player.reply(QStringLiteral("[modbot] ") + f_text);
        }
    }
}

void ModbotPlugin::warnPlayer(const Verdict &f_verdict, const QString &f_text)
{
    auto l_speaker = m_context->player(f_verdict.client_session_id);
    if (l_speaker && l_speaker->ipid() == f_verdict.ipid) {
        l_speaker->reply(f_text);
        return;
    }
    // The session is gone or renumbered; reach whoever holds the ipid now.
    QList<akashi::TargetPlayer> l_players = m_context->players();
    for (akashi::TargetPlayer &l_player : l_players) {
        if (l_player.ipid() == f_verdict.ipid) {
            l_player.reply(f_text);
        }
    }
}

void ModbotPlugin::logAction(const QString &f_ipid, const QString &f_text)
{
    m_context->log({.type = QStringLiteral("modbot"),
                    .message = f_text,
                    .moderator = s_name,
                    .target_ipid = f_ipid});
}

void ModbotPlugin::onVerdict(const Verdict &f_verdict)
{
    QString l_text;
    switch (f_verdict.action) {
    case Verdict::Action::Warn:
        warnPlayer(f_verdict, QStringLiteral("You have been warned by the automated moderator for %1.").arg(f_verdict.reason));
        l_text = QStringLiteral("warned %1 for %2").arg(f_verdict.ipid, f_verdict.reason);
        break;
    case Verdict::Action::Mute:
    {
        const QDateTime l_until = QDateTime::currentDateTime().addSecs(qint64(f_verdict.mute_minutes) * 60);
        m_context->moderation()->applyTimedSanction(f_verdict.ipid, akashi::sanction::muted, l_until, s_name);
        warnPlayer(f_verdict, QStringLiteral("You have been muted for %1 minutes by the automated moderator for %2.").arg(QString::number(f_verdict.mute_minutes), f_verdict.reason));
        l_text = QStringLiteral("muted %1 for %2 minutes for %3").arg(f_verdict.ipid, QString::number(f_verdict.mute_minutes), f_verdict.reason);
        break;
    }
    case Verdict::Action::Kick:
        m_context->moderation()->kick(f_verdict.ipid, QStringLiteral("Kicked by the automated moderator for ") + f_verdict.reason, s_name);
        l_text = QStringLiteral("kicked %1 for %2").arg(f_verdict.ipid, f_verdict.reason);
        break;
    }
    notifyModerators(l_text);
    logAction(f_verdict.ipid, l_text);
}
