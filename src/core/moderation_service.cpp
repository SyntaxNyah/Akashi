#include "core/moderation_service.h"

#include "akashi/event.h"
#include "akashi/log_event.h"
#include "akashi/logging_categories.h"
#include "akashi/sanctions.h"
#include "core/character_list.h"
#include "core/client_identity.h"
#include "core/client_person.h"
#include "core/ipid.h"
#include "core/player_directory.h"
#include "core/scheduler.h"
#include "core/server_database.h"
#include "log/log.h"
#include "protocol/ao2/moderation.h"
#include "world/rule_registry.h"

#include <QRegularExpression>

#include <algorithm>

namespace akashi {

CoreModerationService::CoreModerationService(const ServerDatabase &f_database, PlayerDirectory &f_players, const CharacterList &f_characters, Scheduler &f_scheduler,
                                             Log &f_log, RuleRegistry &f_rules, ServiceRegistry *f_services) :
    m_database(f_database),
    m_players(f_players),
    m_characters(f_characters),
    m_scheduler(f_scheduler),
    m_log(f_log),
    m_rules(f_rules),
    m_services(f_services)
{}

static QList<BanHistoryEntry> toHistory(const QList<BanInfo> &f_bans)
{
    QList<BanHistoryEntry> l_history;
    l_history.reserve(f_bans.size());
    for (const BanInfo &l_ban : f_bans) {
        BanHistoryEntry l_entry;
        l_entry.ban_id = l_ban.id;
        l_entry.ipid = l_ban.ipid;
        l_entry.hdid = l_ban.hdid;
        l_entry.time = l_ban.time;
        l_entry.duration = l_ban.duration;
        l_entry.reason = l_ban.reason;
        l_entry.moderator = l_ban.moderator;
        l_history.append(l_entry);
    }
    return l_history;
}

QList<BanHistoryEntry> CoreModerationService::banHistory(const QString &f_ipid) const
{
    return toHistory(m_database.bans.byIpid(f_ipid));
}

QList<BanHistoryEntry> CoreModerationService::banHistoryByHwid(const QString &f_hwid) const
{
    return toHistory(m_database.bans.byHwid(f_hwid));
}

QList<SanctionEntry> CoreModerationService::activeSanctions(const QString &f_ipid) const
{
    QList<SanctionEntry> l_sanctions;
    const QList<SanctionInfo> l_rows = m_database.sanctions.activeFor(f_ipid, {}, QDateTime::currentSecsSinceEpoch());
    l_sanctions.reserve(l_rows.size());
    for (const SanctionInfo &l_row : l_rows) {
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
    const QList<ClientPerson *> l_clients = removeSanction(f_ipid, f_sanction_id);
    for (ClientPerson *l_client : l_clients) {
        l_client->active_identity->sendServerMessage(QStringLiteral("Your \"%1\" sanction has been lifted.").arg(f_sanction_id));
    }
}

int CoreModerationService::kick(const QString &f_ipid, const QString &f_reason, const QString &f_issuer)
{
    const QList<ClientPerson *> l_clients = m_players.clientsByIpid(f_ipid);
    kickClients(l_clients, f_ipid, f_reason, f_issuer);
    return static_cast<int>(l_clients.size());
}

int CoreModerationService::ban(const QString &f_ipid, qint64 f_duration_seconds, const QString &f_reason, const QString &f_issuer)
{
    const auto l_notice = [&f_reason](int f_ban_id, const QString &f_until) {
        return f_reason + QStringLiteral("\nID: %1\nUntil: %2").arg(QString::number(f_ban_id), f_until);
    };
    return banPlayers(personWithIpid(f_ipid), f_duration_seconds, f_reason, f_issuer, QStringLiteral("Permanently."), l_notice).clients_kicked;
}

static QString sanctionJobId(const QString &f_ipid, const QString &f_sanction)
{
    return QStringLiteral("lift %1 %2").arg(f_sanction, f_ipid);
}

void CoreModerationService::kickClients(const QList<ClientPerson *> &f_targets, const QString &f_target_ipid, const QString &f_reason, const QString &f_moderator)
{
    if (f_targets.isEmpty()) {
        return;
    }
    for (ClientPerson *l_client : f_targets) {
        l_client->write(ao2::KickToClient{.reason = f_reason}.write());
        l_client->closeConnection();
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

// Enough for a troll who left a while ago on a busy server.
static const int LEFT_PEOPLE_LIMIT = 50;

static Person personOf(const ClientPerson &f_client)
{
    const QString l_ooc_name = f_client.active_identity->oocName();
    const QString l_character = f_client.active_identity->character();
    QString l_name = l_character.isEmpty() ? l_ooc_name : l_ooc_name.isEmpty() ? l_character
                                                                               : l_character + " (" + l_ooc_name + ")";
    return {.ipid = f_client.ipid, .full_ipid = f_client.full_ipid, .hwid = f_client.hwid, .address = f_client.address, .name = l_name.isEmpty() ? QStringLiteral("somebody without a name") : l_name, .was_seen = true};
}

void CoreModerationService::rememberLeft(const ClientPerson &f_client)
{
    if (m_left.size() == LEFT_PEOPLE_LIMIT) {
        m_left.removeFirst();
    }
    m_left.append({++m_last_left_number, personOf(f_client), f_client.sessionId(), QDateTime::currentDateTime()});
}

Person CoreModerationService::personWithIpid(const QString &f_ipid) const
{
    const QList<ClientPerson *> l_online = m_players.clientsByIpid(f_ipid);
    if (!l_online.isEmpty()) {
        return personOf(*l_online.first());
    }
    const auto l_left = std::find_if(m_left.crbegin(), m_left.crend(), [&](const LeftPerson &f_left) { return f_left.person.ipid == f_ipid; });
    return l_left != m_left.crend() ? l_left->person : Person{.ipid = f_ipid, .name = f_ipid};
}

std::optional<Person> CoreModerationService::personWithHwid(const QString &f_hwid) const
{
    if (f_hwid.isEmpty()) {
        return std::nullopt;
    }
    const QList<ClientPerson *> l_online = m_players.clientsByHwid(f_hwid);
    if (!l_online.isEmpty()) {
        return personOf(*l_online.first());
    }
    const auto l_left = std::find_if(m_left.crbegin(), m_left.crend(), [&](const LeftPerson &f_left) { return f_left.person.hwid == f_hwid; });
    if (l_left != m_left.crend()) {
        return l_left->person;
    }
    // Clients choose what they send, so nothing shows that a text is a hardware
    // id. A short one nobody knows is more likely a name or a typing mistake.
    static const int s_surely_hwid = 16;
    if (f_hwid.size() >= s_surely_hwid || !m_database.bans.byHwid(f_hwid).isEmpty() || m_database.sanctions.knowsHwid(f_hwid)) {
        return Person{.hwid = f_hwid, .name = f_hwid};
    }
    return std::nullopt;
}

std::optional<Person> CoreModerationService::findPerson(const QString &f_text, QString &f_error) const
{
    const QString l_text = f_text.trimmed().toLower();
    // Longer numbers are IPIDs that happen to have no letter.
    static const QRegularExpression s_id(QStringLiteral("^[0-9]{1,6}$"));
    static const QRegularExpression s_left(QStringLiteral("^l[0-9]{1,9}$"));
    static const QRegularExpression s_ipid(QStringLiteral("^[0-9a-f]{%1}$").arg(IPID_LENGTH));
    if (s_id.match(l_text).hasMatch()) {
        const int l_id = l_text.toInt();
        if (const ClientIdentity *l_identity = m_players.identityById(l_id)) {
            Person l_person = personOf(l_identity->person());
            l_person.client_id = l_id;
            return l_person;
        }
        f_error = QStringLiteral("No client with ID %1 found.").arg(l_id);
        const auto l_left = std::find_if(m_left.crbegin(), m_left.crend(), [&](const LeftPerson &f_left) { return f_left.client_id == l_id; });
        if (l_left != m_left.crend()) {
            f_error += QStringLiteral(" %1 had it and has left, use L%2 for them.").arg(l_left->person.name).arg(l_left->number);
        }
        return std::nullopt;
    }
    if (s_left.match(l_text).hasMatch()) {
        const int l_number = l_text.mid(1).toInt();
        for (const LeftPerson &l_left : m_left) {
            if (l_left.number == l_number) {
                return l_left.person;
            }
        }
        f_error = QStringLiteral("Nobody in the list of those who left is L%1. See /left.").arg(l_number);
        return std::nullopt;
    }
    if (s_ipid.match(l_text).hasMatch()) {
        // A hardware id can look the same. Who is known decides.
        const Person l_person = personWithIpid(l_text);
        return l_person.was_seen ? l_person : personWithHwid(f_text.trimmed()).value_or(l_person);
    }
    if (const std::optional<Person> l_person = personWithHwid(f_text.trimmed())) {
        return l_person;
    }
    f_error = QStringLiteral("\"%1\" is nobody. Use the ID of a player, L and a number from /left, an IPID or a hardware ID.").arg(f_text);
    return std::nullopt;
}

CoreModerationService::BanResult CoreModerationService::banPlayers(const Person &f_person, long long f_duration_secs, const QString &f_reason, const QString &f_moderator, const QString &f_perma_text, const std::function<QString(int f_ban_id, const QString &f_until)> &f_notice)
{
    BanInfo l_ban;
    l_ban.reason = f_reason;
    l_ban.moderator = f_moderator;
    l_ban.duration = f_duration_secs;
    l_ban.time = QDateTime::currentSecsSinceEpoch();

    const QString l_duration_text = l_ban.untilText(f_perma_text);

    BanResult l_result;
    const QList<ClientPerson *> l_targets = m_players.clientsOfPerson(f_person.ipid, f_person.hwid);

    // One row per distinct address and hardware id, so every machine behind
    // the IPID is covered, and the person too when they have left.
    QStringList l_banned;
    const auto l_store = [&](const QString &f_ipid, const QString &f_full_ipid, const QString &f_hwid, const QHostAddress &f_address) {
        if (l_banned.contains(f_ipid + f_hwid)) {
            return;
        }
        l_banned.append(f_ipid + f_hwid);
        l_ban.ipid = f_ipid;
        l_ban.full_ipid = f_full_ipid;
        l_ban.hdid = f_hwid;
        l_ban.ip = f_address;
        if (const std::optional<int> l_id = m_database.bans.add(l_ban)) {
            l_result.ban_id = l_result.ban_id < 0 ? *l_id : l_result.ban_id;
        }
        else {
            l_result.saved = false;
        }
    };
    for (const ClientPerson *l_client : l_targets) {
        l_store(l_client->ipid, l_client->full_ipid, l_client->hwid, l_client->address);
    }
    if (l_targets.isEmpty() || !f_person.hwid.isEmpty()) {
        l_store(f_person.ipid, f_person.full_ipid, f_person.hwid, f_person.address);
    }
    l_result.clients_kicked = l_targets.size();

    const QString l_notice = f_notice ? f_notice(l_result.ban_id, l_duration_text) : f_reason;
    for (ClientPerson *l_client : l_targets) {
        l_client->write(ao2::BanToClient{.reason = l_notice}.write());
        l_client->closeConnection();
    }

    m_log.add(LogEvent{.type = log_type::Ban,
                       .message = f_reason,
                       .moderator = f_moderator,
                       .target_ipid = f_person.ipid,
                       .duration = l_duration_text});

    const BanIssuedEvent l_event{
        .ban_id = l_result.ban_id,
        .moderator = f_moderator,
        .target_ipid = f_person.ipid,
        .duration = l_duration_text,
        .reason = f_reason};
    m_rules.publish(BanIssuedEvent::id, eventToMap(l_event), m_services);

    return l_result;
}

QList<ClientPerson *> CoreModerationService::applySanction(const QString &f_ipid, const QString &f_hwid, const QString &f_sanction, const QString &f_moderator, const std::optional<QDateTime> &f_until, const QString &f_data, ClientPerson *f_exempt)
{
    // An untimed sanction holds until lifted by hand: the row stores -1
    // and any older scheduled lift must not cut it short.
    const qint64 l_expires = f_until.has_value() ? f_until->toSecsSinceEpoch() : -1;
    m_database.sanctions.set({f_ipid, f_sanction, f_moderator,
                              QDateTime::currentSecsSinceEpoch(), l_expires, f_hwid, f_data, personWithIpid(f_ipid).full_ipid});
    if (f_until.has_value()) {
        scheduleSanctionLift(f_ipid, f_sanction, *f_until);
    }
    else {
        m_scheduler.cancel(sanctionJobId(f_ipid, f_sanction));
    }
    QList<ClientPerson *> l_clients = m_players.clientsOfPerson(f_ipid, f_hwid);
    l_clients.removeAll(f_exempt);
    for (ClientPerson *l_client : l_clients) {
        applySanctionToPerson(l_client, f_sanction, f_data);
    }
    return l_clients;
}

QList<ClientPerson *> CoreModerationService::removeSanction(const QString &f_ipid, const QString &f_sanction, const QString &f_hwid)
{
    // A sanction is stored under the address it was given at and follows the
    // person's hardware id. They may have come back from another address since,
    // so every row that covers them goes, or the next connection brings the
    // sanction back.
    QStringList l_hwids{f_hwid};
    if (const auto l_row = m_database.sanctions.find(f_ipid, f_sanction)) {
        l_hwids.append(l_row->hwid);
    }
    QList<ClientPerson *> l_clients = m_players.clientsByIpid(f_ipid);
    for (const ClientPerson *l_client : std::as_const(l_clients)) {
        l_hwids.append(l_client->hwid);
    }
    l_hwids.removeAll(QString());
    l_hwids.removeDuplicates();

    QStringList l_ipids{f_ipid};
    for (const QString &l_hwid : std::as_const(l_hwids)) {
        const QList<SanctionInfo> l_rows = m_database.sanctions.activeFor(f_ipid, l_hwid, QDateTime::currentSecsSinceEpoch());
        for (const SanctionInfo &l_row : l_rows) {
            if (l_row.sanction == f_sanction) {
                l_ipids.append(l_row.ipid);
            }
        }
        const QList<ClientPerson *> l_same_hwid = m_players.clientsByHwid(l_hwid);
        for (ClientPerson *l_client : l_same_hwid) {
            if (!l_clients.contains(l_client)) {
                l_clients.append(l_client);
            }
        }
    }
    l_ipids.removeDuplicates();
    for (const QString &l_ipid : std::as_const(l_ipids)) {
        m_database.sanctions.remove(l_ipid, f_sanction);
        m_scheduler.cancel(sanctionJobId(l_ipid, f_sanction));
    }
    for (ClientPerson *l_client : std::as_const(l_clients)) {
        clearSanctionOnPerson(l_client, f_sanction);
    }
    return l_clients;
}

void CoreModerationService::armStoredSanctions()
{
    const QList<SanctionInfo> l_stored = m_database.sanctions.all();
    int l_armed = 0;
    for (const SanctionInfo &l_sanction : l_stored) {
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

void CoreModerationService::applyStoredSanctions(ClientPerson &f_client)
{
    const QList<SanctionInfo> l_active = m_database.sanctions.activeFor(f_client.full_ipid.isEmpty() ? f_client.ipid : f_client.full_ipid, f_client.hwid, QDateTime::currentSecsSinceEpoch());
    for (const SanctionInfo &l_sanction : l_active) {
        applySanctionToPerson(&f_client, l_sanction.sanction, l_sanction.data);
    }
}

void CoreModerationService::applyTimedSanction(const QString &f_ipid, const QString &f_sanction, const QDateTime &f_until, const QString &f_moderator)
{
    applySanction(f_ipid, personWithIpid(f_ipid).hwid, f_sanction, f_moderator, f_until);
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
    const auto l_row = m_database.sanctions.find(f_ipid, f_sanction);
    m_database.sanctions.remove(f_ipid, f_sanction);
    const QList<ClientPerson *> l_clients = m_players.clientsOfPerson(f_ipid, l_row ? l_row->hwid : QString());
    const qint64 l_now = QDateTime::currentSecsSinceEpoch();
    for (ClientPerson *l_client : l_clients) {
        const QList<SanctionInfo> l_left = m_database.sanctions.activeFor(l_client->ipid, l_client->hwid, l_now);
        if (std::any_of(l_left.begin(), l_left.end(), [&f_sanction](const SanctionInfo &f_row) { return f_row.sanction == f_sanction; })) {
            continue;
        }
        clearSanctionOnPerson(l_client, f_sanction);
        l_client->active_identity->sendServerMessage(QStringLiteral("Your \"%1\" sanction has expired.").arg(f_sanction));
    }
    qCInfo(akashiServer).noquote() << QStringLiteral("Sanction \"%1\" on %2 expired.").arg(f_sanction, f_ipid);
}

void CoreModerationService::applySanctionToPerson(ClientPerson *f_client, const QString &f_sanction, const QString &f_data)
{
    f_client->setSanction(f_sanction, true);
    if (f_sanction == sanction::charcurse) {
        // The payload carries character names; a name the roster no
        // longer knows resolves to -1, which reads as "may go back to
        // character select" rather than pinning the person to nothing.
        f_client->charcurse_list.clear();
        const QStringList l_names = f_data.split(QLatin1Char(','));
        for (const QString &l_name : l_names) {
            f_client->charcurse_list.append(m_characters.idOf(l_name));
        }
    }
}

void CoreModerationService::clearSanctionOnPerson(ClientPerson *f_client, const QString &f_sanction)
{
    f_client->setSanction(f_sanction, false);
    if (f_sanction == sanction::charcurse) {
        f_client->charcurse_list.clear();
    }
}

} // namespace akashi
