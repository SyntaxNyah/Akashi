#include "core/server_database.h"

#include "akashi/logging_categories.h"
#include "core/ipid.h"
#include "shared/crypto_helper.h"

#include <QHash>
#include <QSet>
#include <QStringList>

#include <algorithm>

namespace akashi {

static const QStringList INDEXES{
    QStringLiteral("CREATE INDEX IF NOT EXISTS bans_ipid_time ON bans(IPID, TIME)"),
    QStringLiteral("CREATE INDEX IF NOT EXISTS bans_hdid_time ON bans(HDID, TIME)"),
    QStringLiteral("CREATE INDEX IF NOT EXISTS bans_ip ON bans(IP)"),
    QStringLiteral("CREATE INDEX IF NOT EXISTS users_username ON users(USERNAME)"),
};

static bool changeAll(const Database &f_database, const QStringList &f_statements)
{
    return std::all_of(f_statements.begin(), f_statements.end(), [&](const QString &f_sql) { return f_database.change(f_sql).has_value(); });
}

static bool addColumn(const Database &f_database, const QString &f_table, const QString &f_column, const QString &f_type)
{
    return f_database.columns(f_table).contains(f_column) ||
           f_database.change(QStringLiteral("ALTER TABLE %1 ADD COLUMN %2 %3").arg(f_table, f_column, f_type));
}

ServerDatabase::ServerDatabase(const Database &f_database) :
    bans(f_database),
    sanctions(f_database),
    accounts(f_database),
    m_database(f_database)
{
    const int l_version = m_database.version();
    if (l_version > VERSION) {
        qCCritical(akashiDb).noquote() << "The database is of version" << l_version << "but this server only knows" << VERSION
                                       << "- it was used by a newer one. Use that, or put back the copy from before the update.";
        return;
    }
    // A new database gets the current tables and none of the old updates.
    const bool l_is_new = !m_database.tables().contains(QStringLiteral("bans"));
    m_is_ready = (l_is_new || updateTables()) && makeTables() && (!l_is_new || m_database.setVersion(VERSION)) && loadIpidKey();
}

QString ServerDatabase::fullIpidOf(const QHostAddress &f_address) const
{
    return fullIpid(f_address, m_ipid_key);
}

bool ServerDatabase::makeTables() const
{
    return changeAll(m_database, {
                                     QStringLiteral("CREATE TABLE IF NOT EXISTS bans ('ID' INTEGER, 'IPID' TEXT, 'HDID' TEXT, 'IP' TEXT, 'TIME' INTEGER, 'REASON' TEXT, 'DURATION' INTEGER, 'MODERATOR' TEXT, PRIMARY KEY('ID' AUTOINCREMENT))"),
                                     QStringLiteral("CREATE TABLE IF NOT EXISTS users ('ID' INTEGER, 'USERNAME' TEXT, 'SALT' TEXT, 'PASSWORD' TEXT, 'ACL' TEXT, PRIMARY KEY('ID' AUTOINCREMENT))"),
                                     QStringLiteral("CREATE TABLE IF NOT EXISTS sanctions ('ID' INTEGER, 'IPID' TEXT NOT NULL, 'SANCTION' TEXT NOT NULL, 'MODERATOR' TEXT, 'ISSUED' INTEGER, 'EXPIRES' INTEGER NOT NULL, 'HWID' TEXT NOT NULL DEFAULT '', 'DATA' TEXT NOT NULL DEFAULT '', PRIMARY KEY('ID' AUTOINCREMENT), UNIQUE('IPID', 'SANCTION'))"),
                                 }) &&
           changeAll(m_database, INDEXES);
}

bool ServerDatabase::updateTables() const
{
    return m_database.update({
        {1, [this](const Database &f_database) {
             return addColumn(f_database, QStringLiteral("bans"), QStringLiteral("MODERATOR"), QStringLiteral("TEXT"));
         }},
        {2, [](const Database &f_database) {
             return f_database.change(QStringLiteral("CREATE TABLE IF NOT EXISTS users ('ID' INTEGER, 'USERNAME' TEXT, 'SALT' TEXT, 'PASSWORD' TEXT, 'ACL' TEXT, PRIMARY KEY('ID' AUTOINCREMENT))")) &&
                    f_database.change(QStringLiteral("UPDATE users SET ACL = 'SUPER' WHERE USERNAME = 'root'"));
         }},
        // The ban checks run on every connection; without these they go through the whole table.
        {3, [](const Database &f_database) { return changeAll(f_database, INDEXES); }},
        // Punishments are stored, so they hold when somebody comes back.
        {4, [](const Database &f_database) {
             return f_database.change(QStringLiteral("CREATE TABLE IF NOT EXISTS sanctions ('ID' INTEGER, 'IPID' TEXT NOT NULL, 'SANCTION' TEXT NOT NULL, 'MODERATOR' TEXT, 'ISSUED' INTEGER, 'EXPIRES' INTEGER NOT NULL, PRIMARY KEY('ID' AUTOINCREMENT), UNIQUE('IPID', 'SANCTION'))")).has_value();
         }},
        {5, [](const Database &f_database) {
             const QString l_type = QStringLiteral("TEXT NOT NULL DEFAULT ''");
             return addColumn(f_database, QStringLiteral("sanctions"), QStringLiteral("HWID"), l_type) &&
                    addColumn(f_database, QStringLiteral("sanctions"), QStringLiteral("DATA"), l_type);
         }},
        // IPIDs are made with a key now. loadIpidKey() makes it and converts the
        // bans. Punishments are short-lived, so they stay as they are and are
        // only found by the hardware id.
        {6, [](const Database &) { return true; }},
    });
}

bool ServerDatabase::loadIpidKey()
{
    // A key that cannot be read must not be replaced by another one, because
    // that changes the IPID of everybody.
    if (!m_database.change(QStringLiteral("CREATE TABLE IF NOT EXISTS ipid_key ('KEY' TEXT NOT NULL)"))) {
        return false;
    }
    const auto l_rows = m_database.read(QStringLiteral("SELECT KEY FROM ipid_key"));
    if (!l_rows) {
        qCCritical(akashiDb) << "The key for the IPIDs could not be read.";
        return false;
    }
    if (!l_rows->isEmpty()) {
        m_ipid_key = QByteArray::fromHex(l_rows->constFirst().value(0).toString().toLatin1());
        if (m_ipid_key.isEmpty()) {
            qCCritical(akashiDb) << "The key for the IPIDs is damaged. Put back a copy of the database, or empty the table ipid_key to get a new key.";
        }
        return !m_ipid_key.isEmpty();
    }
    m_ipid_key = CryptoHelper::randbytes(32);
    if (!m_database.begin()) {
        return false;
    }
    if (m_database.change(QStringLiteral("INSERT INTO ipid_key(KEY) VALUES(?)"), {QString::fromLatin1(m_ipid_key.toHex())}) && convertBans() && m_database.commit()) {
        return true;
    }
    m_database.rollback();
    return false;
}

bool ServerDatabase::convertBans() const
{
    const auto l_stored = bans.all();
    if (!l_stored) {
        return false;
    }
    const QList<BanInfo> &l_bans = *l_stored;
    // A ban without an address can get the IPID of another one of the person.
    QHash<QString, QSet<QString>> l_new_ipids;
    for (const BanInfo &l_ban : l_bans) {
        if (!l_ban.ip.isNull() && !l_ban.ipid.isEmpty()) {
            l_new_ipids[l_ban.ipid].insert(fullIpidOf(l_ban.ip));
        }
    }
    int l_converted = 0;
    QStringList l_without_effect;
    for (const BanInfo &l_ban : l_bans) {
        const QSet<QString> l_known = l_new_ipids.value(l_ban.ipid);
        if (l_ban.ip.isNull() && l_known.size() != 1) {
            if (l_ban.hdid.isEmpty() && l_ban.isActive()) {
                l_without_effect.append(QString::number(l_ban.id));
            }
            continue;
        }
        if (!m_database.change(QStringLiteral("UPDATE bans SET IPID = ? WHERE ID = ?"), {l_ban.ip.isNull() ? *l_known.begin() : fullIpidOf(l_ban.ip), l_ban.id})) {
            return false;
        }
        ++l_converted;
    }
    if (!l_bans.isEmpty()) {
        qCInfo(akashiDb) << "Converted" << l_converted << "of" << l_bans.size() << "ban entries to the new IPIDs.";
    }
    if (!l_without_effect.isEmpty()) {
        qCWarning(akashiDb).noquote() << "These bans have neither an address nor a hardware id and stop nobody any more:" << l_without_effect.join(QStringLiteral(", "))
                                      << "- look at them with /baninfo, and ban the person again when they show up.";
    }
    return true;
}

} // namespace akashi
