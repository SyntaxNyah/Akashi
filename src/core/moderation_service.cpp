#include "core/moderation_service.h"

#include "akashi/event.h"
#include "akashi/log_event.h"
#include "akashi/logging_categories.h"
#include "akashi/sanctions.h"
#include "core/character_list.h"
#include "core/client_session.h"
#include "core/db_manager.h"
#include "core/player_directory.h"
#include "core/scheduler.h"
#include "log/log.h"
#include "protocol/ao2/moderation.h"
#include "world/rule_registry.h"

#include <algorithm>

namespace akashi {

CoreModerationService::CoreModerationService(DbManager &f_db, PlayerDirectory &f_players, const CharacterList &f_characters, Scheduler &f_scheduler,
                                             Log &f_log, RuleRegistry &f_rules, ServiceRegistry *f_services) :
    m_db(f_db),
    m_players(f_players),
    m_characters(f_characters),
    m_scheduler(f_scheduler),
    m_log(f_log),
    m_rules(f_rules),
    m_services(f_services)
{}

static QList<BanHistoryEntry> toHistory(const QList<DbManager::BanInfo> &f_bans)
{
    QList<BanHistoryEntry> l_history;
    l_history.reserve(f_bans.size());
    for (const DbManager::BanInfo &l_ban : f_bans) {
        BanHistoryEntry l_entry;
        l_entry.ban_id = l_ban.id;
        l_entry.ipid = l_ban.ipid;
        l_entry.hdid = l_ban.hdid;
        l_entry.time = static_cast<qint64>(l_ban.time);
        l_entry.duration = l_ban.duration;
        l_entry.reason = l_ban.reason;
        l_entry.moderator = l_ban.moderator;
        l_history.append(l_entry);
    }
    return l_history;
}

QList<BanHistoryEntry> CoreModerationService::banHistory(const QString &f_ipid) const
{
    return toHistory(m_db.banInfo(QStringLiteral("ipid"), f_ipid));
}

QList<BanHistoryEntry> CoreModerationService::banHistoryByHwid(const QString &f_hwid) const
{
    return toHistory(m_db.banInfo(QStringLiteral("hdid"), f_hwid));
}

QList<SanctionEntry> CoreModerationService::activeSanctions(const QString &f_ipid) const
{
    QList<SanctionEntry> l_sanctions;
    const QList<DbManager::SanctionInfo> l_rows = m_db.sanctionsFor(f_ipid, QDateTime::currentSecsSinceEpoch());
    l_sanctions.reserve(l_rows.size());
    for (const DbManager::SanctionInfo &l_row : l_rows) {
        SanctionEntry l_entry;
        l_entry.ipid = l_row.ipid;
        l_entry.sanction = l_row.sanction;
        l_entry.issuer = l_row.moderator;
        l_entry.issued = l_row.issued;
        l_entry.expires = l_row.expires;
        l_entry.hwid = l_row.hwid;
        l_sanctions.append(l_entry);
    }
    return l_sanctions;
}

void CoreModerationService::liftSanction(const QString &f_ipid, const QString &f_sanction_id)
{
    const QList<ClientSession *> l_clients = removeSanction(f_ipid, f_sanction_id);
    for (ClientSession *l_client : l_clients) {
        l_client->sendServerMessage(QStringLiteral("Your \"%1\" sanction has been lifted.").arg(f_sanction_id));
    }
}

int CoreModerationService::kick(const QString &f_ipid, const QString &f_reason, const QString &f_issuer)
{
    const QList<ClientSession *> l_clients = m_players.sessionsByIpid(f_ipid);
    kickClients(l_clients, f_ipid, f_reason, f_issuer);
    return static_cast<int>(l_clients.size());
}

int CoreModerationService::ban(const QString &f_ipid, qint64 f_duration_seconds, const QString &f_reason, const QString &f_issuer)
{
    const auto l_notice = [&f_reason](int f_ban_id, const QString &f_until) {
        return f_reason + QStringLiteral("\nID: %1\nUntil: %2").arg(QString::number(f_ban_id), f_until);
    };
    return banPlayers(f_ipid, f_duration_seconds, f_reason, f_issuer, QStringLiteral("Permanently."), l_notice).clients_kicked;
}

static QString sanctionJobId(const QString &f_ipid, const QString &f_sanction)
{
    return QStringLiteral("lift %1 %2").arg(f_sanction, f_ipid);
}

void CoreModerationService::kickClients(const QList<ClientSession *> &f_targets, const QString &f_target_ipid, const QString &f_reason, const QString &f_moderator)
{
    if (f_targets.isEmpty()) {
        return;
    }
    for (ClientSession *l_client : f_targets) {
        l_client->sendPacket(ao2::KickToClient{.reason = f_reason}.write());
        l_client->closeSocket();
    }
    m_log.add(LogEvent{.type = log_type::Kick,
                       .message = f_reason,
                       .moderator = f_moderator,
                       .target_ipid = f_target_ipid});

    const KickIssuedEvent l_event{
        .moderator = f_moderator,
        .target_ipid = f_target_ipid,
        .reason = f_reason};
    m_rules.publish(KickIssuedEvent::id, eventToMap(l_event), m_services);
}

CoreModerationService::BanResult CoreModerationService::banPlayers(const QString &f_ipid, long long f_duration_secs, const QString &f_reason, const QString &f_moderator, const QString &f_perma_text, const std::function<QString(int f_ban_id, const QString &f_until)> &f_notice)
{
    DbManager::BanInfo l_ban;
    l_ban.ipid = f_ipid;
    l_ban.reason = f_reason;
    l_ban.moderator = f_moderator;
    l_ban.duration = f_duration_secs;
    l_ban.time = QDateTime::currentSecsSinceEpoch();

    const QString l_duration_text = l_ban.untilText(f_perma_text);

    BanResult l_result;
    const QList<ClientSession *> l_targets = m_players.sessionsByIpid(f_ipid);
    if (!l_targets.isEmpty()) {
        l_ban.full_ipid = l_targets.first()->fullIpid();
    }
    else {
        const std::optional<int> l_id = m_db.addBan(l_ban);
        l_result.ban_id = l_id.value_or(-1);
        l_result.saved = l_id.has_value();
    }

    // One row per distinct hardware id, so every machine behind the IPID
    // is covered.
    QStringList l_banned_hwids;
    for (ClientSession *l_client : l_targets) {
        if (l_banned_hwids.contains(l_client->hwid())) {
            continue;
        }
        l_banned_hwids.append(l_client->hwid());
        l_ban.ip = l_client->remoteIp();
        l_ban.hdid = l_client->hwid();
        if (const std::optional<int> l_id = m_db.addBan(l_ban)) {
            l_result.ban_id = *l_id;
        }
        else {
            l_result.saved = false;
        }
    }
    l_result.clients_kicked = l_targets.size();

    const QString l_notice = f_notice ? f_notice(l_result.ban_id, l_duration_text) : f_reason;
    for (ClientSession *l_client : l_targets) {
        l_client->sendPacket(ao2::BanToClient{.reason = l_notice}.write());
        l_client->closeSocket();
    }

    m_log.add(LogEvent{.type = log_type::Ban,
                       .message = f_reason,
                       .moderator = f_moderator,
                       .target_ipid = f_ipid,
                       .duration = l_duration_text});

    const BanIssuedEvent l_event{
        .ban_id = l_result.ban_id,
        .moderator = f_moderator,
        .target_ipid = f_ipid,
        .duration = l_duration_text,
        .reason = f_reason};
    m_rules.publish(BanIssuedEvent::id, eventToMap(l_event), m_services);

    return l_result;
}

QList<ClientSession *> CoreModerationService::applySanction(const QString &f_ipid, const QString &f_hwid, const QString &f_sanction, const QString &f_moderator, const std::optional<QDateTime> &f_until, const QString &f_data, ClientSession *f_exempt)
{
    // An untimed sanction holds until lifted by hand: the row stores -1
    // and any older scheduled lift must not cut it short.
    const qint64 l_expires = f_until.has_value() ? f_until->toSecsSinceEpoch() : -1;
    const QList<ClientSession *> l_online = m_players.sessionsByIpid(f_ipid);
    m_db.upsertSanction({f_ipid, f_sanction, f_moderator,
                         QDateTime::currentSecsSinceEpoch(), l_expires, f_hwid, f_data, l_online.isEmpty() ? QString() : l_online.first()->fullIpid()});
    if (f_until.has_value()) {
        scheduleSanctionLift(f_ipid, f_sanction, *f_until);
    }
    else {
        m_scheduler.cancel(sanctionJobId(f_ipid, f_sanction));
    }
    QList<ClientSession *> l_sessions = m_players.clientsOfPerson(f_ipid, f_hwid);
    l_sessions.removeAll(f_exempt);
    for (ClientSession *l_client : l_sessions) {
        applySanctionToSession(l_client, f_sanction, f_data);
    }
    return l_sessions;
}

QList<ClientSession *> CoreModerationService::removeSanction(const QString &f_ipid, const QString &f_sanction)
{
    // A sanction is stored under the address it was given at and follows the
    // person's hardware id. They may have come back from another address since,
    // so every row that covers them goes, or the next connection brings the
    // sanction back.
    QStringList l_hwids;
    if (const auto l_row = m_db.sanctionRow(f_ipid, f_sanction)) {
        l_hwids.append(l_row->hwid);
    }
    QList<ClientSession *> l_sessions = m_players.sessionsByIpid(f_ipid);
    for (const ClientSession *l_client : std::as_const(l_sessions)) {
        l_hwids.append(l_client->hwid());
    }
    l_hwids.removeAll(QString());
    l_hwids.removeDuplicates();

    QStringList l_ipids{f_ipid};
    for (const QString &l_hwid : std::as_const(l_hwids)) {
        const QList<DbManager::SanctionInfo> l_rows = m_db.sanctionsForIdentity(f_ipid, l_hwid, QDateTime::currentSecsSinceEpoch());
        for (const DbManager::SanctionInfo &l_row : l_rows) {
            if (l_row.sanction == f_sanction) {
                l_ipids.append(l_row.ipid);
            }
        }
        const QList<ClientSession *> l_same_hwid = m_players.sessionsByHwid(l_hwid);
        for (ClientSession *l_client : l_same_hwid) {
            if (!l_sessions.contains(l_client)) {
                l_sessions.append(l_client);
            }
        }
    }
    l_ipids.removeDuplicates();
    for (const QString &l_ipid : std::as_const(l_ipids)) {
        m_db.removeSanction(l_ipid, f_sanction);
        m_scheduler.cancel(sanctionJobId(l_ipid, f_sanction));
    }
    for (ClientSession *l_client : std::as_const(l_sessions)) {
        clearSanctionOnSession(l_client, f_sanction);
    }
    return l_sessions;
}

void CoreModerationService::armStoredSanctions()
{
    const QList<DbManager::SanctionInfo> l_stored = m_db.allSanctions();
    int l_armed = 0;
    for (const DbManager::SanctionInfo &l_sanction : l_stored) {
        if (l_sanction.expires < 0) {
            continue;
        }
        scheduleSanctionLift(l_sanction.ipid, l_sanction.sanction, QDateTime::fromSecsSinceEpoch(l_sanction.expires));
        ++l_armed;
    }
    if (l_armed > 0) {
        qCInfo(akashiServer) << "Armed" << l_armed << "stored sanction lift(s).";
    }
}

void CoreModerationService::applyStoredSanctions(ClientSession *f_client)
{
    const QList<DbManager::SanctionInfo> l_active = m_db.sanctionsForIdentity(f_client->fullIpid().isEmpty() ? f_client->ipid() : f_client->fullIpid(), f_client->hwid(), QDateTime::currentSecsSinceEpoch());
    for (const DbManager::SanctionInfo &l_sanction : l_active) {
        applySanctionToSession(f_client, l_sanction.sanction, l_sanction.data);
    }
}

void CoreModerationService::applyTimedSanction(const QString &f_ipid, const QString &f_sanction, const QDateTime &f_until, const QString &f_moderator)
{
    const QList<ClientSession *> l_online = m_players.sessionsByIpid(f_ipid);
    const QString l_hwid = l_online.isEmpty() ? QString() : l_online.first()->hwid();
    applySanction(f_ipid, l_hwid, f_sanction, f_moderator, f_until);
}

void CoreModerationService::scheduleSanctionLift(const QString &f_ipid, const QString &f_sanction, const QDateTime &f_until)
{
    m_scheduler.schedule(
        sanctionJobId(f_ipid, f_sanction),
        Schedule::once(f_until),
        std::bind_front(&CoreModerationService::onSanctionExpired, this, f_ipid, f_sanction));
}

void CoreModerationService::onSanctionExpired(const QString &f_ipid, const QString &f_sanction)
{
    // Only this one ran out; another row may still hold the same person.
    const auto l_row = m_db.sanctionRow(f_ipid, f_sanction);
    m_db.removeSanction(f_ipid, f_sanction);
    const QList<ClientSession *> l_clients = m_players.clientsOfPerson(f_ipid, l_row ? l_row->hwid : QString());
    const qint64 l_now = QDateTime::currentSecsSinceEpoch();
    for (ClientSession *l_client : l_clients) {
        const QList<DbManager::SanctionInfo> l_left = m_db.sanctionsForIdentity(l_client->ipid(), l_client->hwid(), l_now);
        if (std::any_of(l_left.begin(), l_left.end(), [&f_sanction](const DbManager::SanctionInfo &f_row) { return f_row.sanction == f_sanction; })) {
            continue;
        }
        clearSanctionOnSession(l_client, f_sanction);
        l_client->sendServerMessage(QStringLiteral("Your \"%1\" sanction has expired.").arg(f_sanction));
    }
    qCInfo(akashiServer).noquote() << QStringLiteral("Sanction \"%1\" on %2 expired.").arg(f_sanction, f_ipid);
}

void CoreModerationService::applySanctionToSession(ClientSession *f_client, const QString &f_sanction, const QString &f_data)
{
    f_client->setSanction(f_sanction, true);
    if (f_sanction == sanction::charcurse) {
        // The payload carries character names; a name the roster no
        // longer knows resolves to -1, which reads as "may go back to
        // character select" rather than pinning the person to nothing.
        f_client->clearCharCurse();
        const QStringList l_names = f_data.split(QLatin1Char(','));
        for (const QString &l_name : l_names) {
            f_client->addCharCurse(m_characters.idOf(l_name));
        }
    }
}

void CoreModerationService::clearSanctionOnSession(ClientSession *f_client, const QString &f_sanction)
{
    f_client->setSanction(f_sanction, false);
    if (f_sanction == sanction::charcurse) {
        f_client->clearCharCurse();
    }
}

} // namespace akashi
