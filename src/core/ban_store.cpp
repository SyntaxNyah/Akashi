#include "core/ban_store.h"

#include "akashi/logging_categories.h"
#include "core/ipid.h"

#include <algorithm>
#include <iterator>

namespace akashi {

bool BanInfo::isPermanent() const
{
    return duration == PERMANENT;
}

bool BanInfo::isActive() const
{
    return isPermanent() || time + duration > QDateTime::currentSecsSinceEpoch();
}

QDateTime BanInfo::issued() const
{
    return QDateTime::fromSecsSinceEpoch(time);
}

QDateTime BanInfo::until() const
{
    return issued().addSecs(duration);
}

QString BanInfo::untilText(const QString &f_permanent, const QString &f_format) const
{
    return isPermanent() ? f_permanent : until().toString(f_format);
}

static BanInfo readBan(const DatabaseRow &f_row)
{
    BanInfo l_ban;
    l_ban.id = f_row.value(QStringLiteral("ID")).toInt();
    l_ban.ipid = shortIpid(f_row.value(QStringLiteral("IPID")).toString());
    l_ban.hdid = f_row.value(QStringLiteral("HDID")).toString();
    l_ban.ip = QHostAddress(f_row.value(QStringLiteral("IP")).toString());
    l_ban.time = f_row.value(QStringLiteral("TIME")).toLongLong();
    l_ban.reason = f_row.value(QStringLiteral("REASON")).toString();
    l_ban.duration = f_row.value(QStringLiteral("DURATION")).toLongLong();
    l_ban.moderator = f_row.value(QStringLiteral("MODERATOR")).toString();
    return l_ban;
}

static QList<BanInfo> readBans(const std::optional<QList<DatabaseRow>> &f_rows)
{
    QList<BanInfo> l_bans;
    if (f_rows) {
        std::transform(f_rows->begin(), f_rows->end(), std::back_inserter(l_bans), readBan);
    }
    return l_bans;
}

BanStore::BanStore(const Database &f_database) :
    m_database(f_database)
{}

std::optional<BanInfo> BanStore::activeWhere(const QString &f_condition, const QVariantList &f_values) const
{
    const auto l_rows = m_database.read(QStringLiteral("SELECT * FROM bans WHERE %1 ORDER BY TIME DESC").arg(f_condition), f_values);
    if (!l_rows) {
        qCWarning(akashiDb) << "The ban list could not be checked, so somebody was turned away.";
        BanInfo l_ban;
        l_ban.id = -1;
        l_ban.reason = QStringLiteral("The ban list could not be checked. Try again later.");
        // It ends right now, which shows that it is no real ban.
        l_ban.time = QDateTime::currentSecsSinceEpoch();
        return l_ban;
    }
    // An older ban can still hold when newer ones have ended.
    const QList<BanInfo> l_bans = readBans(l_rows);
    const auto l_active = std::find_if(l_bans.begin(), l_bans.end(), [](const BanInfo &f_ban) { return f_ban.isActive(); });
    return l_active != l_bans.end() ? std::optional(*l_active) : std::nullopt;
}

std::optional<BanInfo> BanStore::activeByIpid(const QString &f_ipid) const
{
    const IpidCondition l_person(f_ipid);
    return activeWhere(l_person.sql, l_person.values);
}

std::optional<BanInfo> BanStore::activeByHwid(const QString &f_hwid) const
{
    return activeWhere(QStringLiteral("HDID = ?"), {f_hwid});
}

QList<BanInfo> BanStore::find(const QString &f_condition, const QVariantList &f_values) const
{
    return readBans(m_database.read(QStringLiteral("SELECT * FROM bans WHERE %1 ORDER BY TIME DESC, ID DESC").arg(f_condition), f_values));
}

QList<BanInfo> BanStore::byIpid(const QString &f_ipid) const
{
    const IpidCondition l_person(f_ipid);
    return find(l_person.sql, l_person.values);
}

QList<BanInfo> BanStore::byHwid(const QString &f_hwid) const
{
    return find(QStringLiteral("HDID = ?"), {f_hwid});
}

std::optional<BanInfo> BanStore::byId(int f_id) const
{
    const QList<BanInfo> l_bans = find(QStringLiteral("ID = ?"), {f_id});
    return l_bans.isEmpty() ? std::nullopt : std::optional(l_bans.first());
}

QList<BanInfo> BanStore::recent() const
{
    QList<BanInfo> l_bans = readBans(m_database.read(QStringLiteral("SELECT * FROM bans ORDER BY TIME DESC LIMIT 5")));
    std::reverse(l_bans.begin(), l_bans.end());
    return l_bans;
}

std::optional<QList<BanInfo>> BanStore::all() const
{
    const auto l_rows = m_database.read(QStringLiteral("SELECT * FROM bans ORDER BY ID"));
    return l_rows ? std::optional(readBans(l_rows)) : std::nullopt;
}

QList<int> BanStore::entriesOf(int f_id) const
{
    const std::optional<BanInfo> l_asked = byId(f_id);
    if (!l_asked) {
        return {};
    }
    // One ban is stored at one moment, and its entries have the address or
    // the computer in common.
    const QList<BanInfo> l_others = find(QStringLiteral("TIME = ?"), {l_asked->time});
    QList<BanInfo> l_found{*l_asked};
    const auto l_belongs = [&](const BanInfo &f_ban) {
        return std::any_of(l_found.begin(), l_found.end(), [&](const BanInfo &f_other) {
            return f_ban.moderator == f_other.moderator && (f_ban.ipid == f_other.ipid || (!f_ban.hdid.isEmpty() && f_ban.hdid == f_other.hdid));
        });
    };
    QList<int> l_ids{f_id};
    for (bool l_has_grown = true; l_has_grown;) {
        l_has_grown = false;
        for (const BanInfo &l_ban : l_others) {
            if (!l_ids.contains(l_ban.id) && l_belongs(l_ban)) {
                l_ids.append(l_ban.id);
                l_found.append(l_ban);
                l_has_grown = true;
            }
        }
    }
    std::sort(l_ids.begin(), l_ids.end());
    return l_ids;
}

std::optional<int> BanStore::add(const BanInfo &f_ban) const
{
    const auto l_change = m_database.change(QStringLiteral("INSERT INTO bans(IPID, HDID, IP, TIME, REASON, DURATION, MODERATOR) VALUES(?, ?, ?, ?, ?, ?, ?)"),
                                            {storedIpid(f_ban.ipid, f_ban.full_ipid), f_ban.hdid, f_ban.ip.toString(), f_ban.time, f_ban.reason, f_ban.duration, f_ban.moderator});
    return l_change ? std::optional(static_cast<int>(l_change->new_id)) : std::nullopt;
}

bool BanStore::changeEntries(int f_id, const QString &f_column, const QVariant &f_value) const
{
    const QList<int> l_ids = entriesOf(f_id);
    bool l_is_done = !l_ids.isEmpty();
    for (const int l_id : l_ids) {
        const auto l_change = m_database.change(QStringLiteral("UPDATE bans SET %1 = ? WHERE ID = ?").arg(f_column), {f_value, l_id});
        l_is_done = l_change && l_change->rows > 0 && l_is_done;
    }
    return l_is_done;
}

bool BanStore::end(int f_id) const
{
    return setDuration(f_id, 0);
}

bool BanStore::setReason(int f_id, const QString &f_reason) const
{
    return changeEntries(f_id, QStringLiteral("REASON"), f_reason);
}

bool BanStore::setDuration(int f_id, qint64 f_seconds) const
{
    return changeEntries(f_id, QStringLiteral("DURATION"), f_seconds);
}

} // namespace akashi
