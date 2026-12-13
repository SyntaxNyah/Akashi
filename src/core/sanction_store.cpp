#include "core/sanction_store.h"

#include "core/ipid.h"

namespace akashi {

// The column takes no NULL, which is what a null QString is stored as.
static QString notNull(const QString &f_text) { return f_text.isNull() ? QStringLiteral("") : f_text; }

static QList<SanctionInfo> readSanctions(const std::optional<QList<DatabaseRow>> &f_rows)
{
    QList<SanctionInfo> l_sanctions;
    for (const DatabaseRow &l_row : f_rows.value_or(QList<DatabaseRow>())) {
        l_sanctions.append({.ipid = shortIpid(l_row.value(QStringLiteral("IPID")).toString()),
                            .sanction = l_row.value(QStringLiteral("SANCTION")).toString(),
                            .moderator = l_row.value(QStringLiteral("MODERATOR")).toString(),
                            .issued = l_row.value(QStringLiteral("ISSUED")).toLongLong(),
                            .expires = l_row.value(QStringLiteral("EXPIRES")).toLongLong(),
                            .hwid = l_row.value(QStringLiteral("HWID")).toString(),
                            .data = l_row.value(QStringLiteral("DATA")).toString(),
                            .full_ipid = {}});
    }
    return l_sanctions;
}

SanctionStore::SanctionStore(const Database &f_database) :
    m_database(f_database)
{}

void SanctionStore::set(const SanctionInfo &f_sanction) const
{
    const QString l_ipid = storedIpid(f_sanction.ipid, f_sanction.full_ipid);
    // One that was stored with only the end of the IPID is the same one.
    remove(l_ipid, f_sanction.sanction);
    m_database.change(QStringLiteral("INSERT OR REPLACE INTO sanctions(IPID, SANCTION, MODERATOR, ISSUED, EXPIRES, HWID, DATA) VALUES(?, ?, ?, ?, ?, ?, ?)"),
                      {l_ipid, f_sanction.sanction, f_sanction.moderator, f_sanction.issued, f_sanction.expires, notNull(f_sanction.hwid), notNull(f_sanction.data)});
}

void SanctionStore::remove(const QString &f_ipid, const QString &f_sanction) const
{
    const IpidCondition l_person(f_ipid);
    m_database.change(QStringLiteral("DELETE FROM sanctions WHERE %1 AND SANCTION = ?").arg(l_person.sql), l_person.values + QVariantList{f_sanction});
}

QList<SanctionInfo> SanctionStore::activeFor(const QString &f_ipid, const QString &f_hwid, qint64 f_now) const
{
    const IpidCondition l_person(f_ipid);
    return readSanctions(m_database.read(QStringLiteral("SELECT * FROM sanctions WHERE (%1 OR (HWID <> '' AND HWID = ?)) AND (EXPIRES < 0 OR EXPIRES > ?)").arg(l_person.sql),
                                         l_person.values + QVariantList{f_hwid, f_now}));
}

std::optional<SanctionInfo> SanctionStore::find(const QString &f_ipid, const QString &f_sanction) const
{
    const IpidCondition l_person(f_ipid);
    const QList<SanctionInfo> l_sanctions = readSanctions(m_database.read(QStringLiteral("SELECT * FROM sanctions WHERE %1 AND SANCTION = ?").arg(l_person.sql),
                                                                          l_person.values + QVariantList{f_sanction}));
    return l_sanctions.isEmpty() ? std::nullopt : std::optional(l_sanctions.first());
}

QList<SanctionInfo> SanctionStore::all() const
{
    return readSanctions(m_database.read(QStringLiteral("SELECT * FROM sanctions")));
}

bool SanctionStore::knowsHwid(const QString &f_hwid) const
{
    return !activeFor({}, f_hwid, 0).isEmpty();
}

} // namespace akashi
