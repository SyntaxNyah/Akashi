#include "core/db_manager.h"

#include "akashi/logging_categories.h"
#include "core/database_service.h"
#include "shared/address.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QMessageAuthenticationCode>
#include <QSet>
#include <QSqlRecord>

#include <algorithm>
#include <functional>

// Runs a prepared query and logs the database's own error when it fails,
// so no query site swallows a failure silently.
static bool execLogged(QSqlQuery &f_query, const char *f_what)
{
    if (f_query.exec()) {
        return true;
    }
    qCWarning(akashiDb).nospace() << f_what << " failed: " << f_query.lastError().text();
    return false;
}

// The same for a one-off statement without bound values.
static bool execLogged(QSqlDatabase &f_db, const QString &f_sql, const char *f_what)
{
    QSqlQuery l_query(f_db);
    if (l_query.exec(f_sql)) {
        return true;
    }
    qCWarning(akashiDb).nospace() << f_what << " failed: " << l_query.lastError().text();
    return false;
}

// The ban in the current row of a SELECT * on the bans table.
static DbManager::BanInfo readBan(const QSqlQuery &f_query)
{
    DbManager::BanInfo l_ban;
    l_ban.id = f_query.value(0).toInt();
    l_ban.ipid = DbManager::shortIpid(f_query.value(1).toString());
    l_ban.hdid = f_query.value(2).toString();
    l_ban.ip = QHostAddress(f_query.value(3).toString());
    l_ban.time = static_cast<unsigned long>(f_query.value(4).toULongLong());
    l_ban.reason = f_query.value(5).toString();
    l_ban.duration = f_query.value(6).toLongLong();
    l_ban.moderator = f_query.value(7).toString();
    return l_ban;
}

bool DbManager::BanInfo::isPermanent() const
{
    return duration == PERMANENT;
}

QDateTime DbManager::BanInfo::issued() const
{
    return QDateTime::fromSecsSinceEpoch(time);
}

QDateTime DbManager::BanInfo::until() const
{
    return issued().addSecs(duration);
}

QString DbManager::BanInfo::untilText(const QString &f_permanent, const QString &f_format) const
{
    return isPermanent() ? f_permanent : until().toString(f_format);
}

DbManager::DbManager(QSqlDatabase f_database) :
    db(f_database)
{
    db_version = checkVersion();
    if (db_version > DB_VERSION) {
        qCCritical(akashiDb).noquote() << "The database is of version" << db_version << "but this server only knows" << DB_VERSION
                                       << "- it was used by a newer one. Use that, or put back the copy from before the update.";
        m_ready = false;
        return;
    }
    // A database without a bans table is brand new; it gets the current
    // schema directly and must never replay the old migrations against it.
    const bool l_fresh = !db.tables().contains(QStringLiteral("bans"));
    execLogged(db, "CREATE TABLE IF NOT EXISTS bans ('ID' INTEGER, 'IPID' TEXT, 'HDID' TEXT, 'IP' TEXT, 'TIME' INTEGER, 'REASON' TEXT, 'DURATION' INTEGER, 'MODERATOR' TEXT, PRIMARY KEY('ID' AUTOINCREMENT))", "creating the bans table");
    execLogged(db, "CREATE TABLE IF NOT EXISTS users ('ID' INTEGER, 'USERNAME' TEXT, 'SALT' TEXT, 'PASSWORD' TEXT, 'ACL' TEXT, PRIMARY KEY('ID' AUTOINCREMENT))", "creating the users table");
    execLogged(db, "CREATE TABLE IF NOT EXISTS sanctions ('ID' INTEGER, 'IPID' TEXT NOT NULL, 'SANCTION' TEXT NOT NULL, 'MODERATOR' TEXT, 'ISSUED' INTEGER, 'EXPIRES' INTEGER NOT NULL, 'HWID' TEXT NOT NULL DEFAULT '', 'DATA' TEXT NOT NULL DEFAULT '', PRIMARY KEY('ID' AUTOINCREMENT), UNIQUE('IPID', 'SANCTION'))", "creating the sanctions table");
    // The lookup indexes are part of the current schema; they carry the
    // same names migration 3 uses, so nothing double-creates.
    execLogged(db, "CREATE INDEX IF NOT EXISTS bans_ipid_time ON bans(IPID, TIME)", "creating a lookup index");
    execLogged(db, "CREATE INDEX IF NOT EXISTS bans_hdid_time ON bans(HDID, TIME)", "creating a lookup index");
    execLogged(db, "CREATE INDEX IF NOT EXISTS bans_ip ON bans(IP)", "creating a lookup index");
    execLogged(db, "CREATE INDEX IF NOT EXISTS users_username ON users(USERNAME)", "creating a lookup index");
    if (l_fresh) {
        execLogged(db, "PRAGMA user_version = " + QString::number(DB_VERSION), "stamping the schema version");
        db_version = DB_VERSION;
    }
    else if (db_version != DB_VERSION) {
        m_ready = copyBeforeUpdate() && updateDB(db_version);
        db_version = checkVersion();
    }
    m_ready = m_ready && loadIpidKey();
}

static const int FULL_IPID_LENGTH = 32;

QString DbManager::fullIpidOf(const QHostAddress &f_address) const
{
    return QString::fromLatin1(QMessageAuthenticationCode::hash(akashi::addressOwner(f_address).toUtf8(), m_ipid_key, QCryptographicHash::Sha256).toHex().left(FULL_IPID_LENGTH));
}

bool DbManager::loadIpidKey()
{
    QSqlQuery l_query(db);
    // A key that cannot be read must not be replaced by another one, because
    // that changes the IPID of everybody.
    if (!l_query.exec(QStringLiteral("CREATE TABLE IF NOT EXISTS ipid_key ('KEY' TEXT NOT NULL)")) || !l_query.exec(QStringLiteral("SELECT KEY FROM ipid_key"))) {
        qCCritical(akashiDb) << "The key for the IPIDs could not be read:" << l_query.lastError().text();
        return false;
    }
    if (l_query.first()) {
        m_ipid_key = QByteArray::fromHex(l_query.value(0).toString().toLatin1());
        if (m_ipid_key.isEmpty()) {
            qCCritical(akashiDb) << "The key for the IPIDs is damaged. Put back a copy of the database, or empty the table ipid_key to get a new key.";
        }
        return !m_ipid_key.isEmpty();
    }
    l_query.finish();
    m_ipid_key = CryptoHelper::randbytes(32);
    return akashi::DatabaseService::applyMigration(db, DB_VERSION, [this](QSqlDatabase &f_db) {
        QSqlQuery l_store(f_db);
        l_store.prepare(QStringLiteral("INSERT INTO ipid_key(KEY) VALUES(?)"));
        l_store.addBindValue(QString::fromLatin1(m_ipid_key.toHex()));
        return l_store.exec() && convertBans(f_db);
    });
}

// Finds the rows of a person, for two values: their IPID and shortIpid() of
// it. A whole one does not match the whole one of somebody else with the same
// end. Where only the end was known it has to be enough.
static QString whereIpid(const QString &f_ipid)
{
    // Bans by hardware id have no IPID, and are not all the same person.
    return f_ipid.size() == FULL_IPID_LENGTH ? QStringLiteral("IPID IN (?, ?)") : QStringLiteral("(IPID <> '' AND substr(IPID, -%1) IN (?, ?))").arg(DbManager::IPID_LENGTH);
}

// Not null, because the column does not take that.
static QString storedIpid(const QString &f_short, const QString &f_full) { return f_full.isEmpty() ? QStringLiteral("") + f_short : f_full; }

bool DbManager::copyBeforeUpdate() const
{
    const QFileInfo l_file(db.databaseName());
    if (!l_file.isFile()) {
        return true; // only in memory
    }
    QDir l_folder(l_file.absolutePath());
    l_folder.mkpath(QStringLiteral("backups"));
    const QString l_copy = l_folder.filePath(QStringLiteral("backups/before-version-%1-%2").arg(QString::number(DB_VERSION), l_file.fileName()));
    if (QFileInfo::exists(l_copy)) {
        return true; // from an update that failed, so it is the same
    }
    QString l_quoted = l_copy;
    l_quoted.replace(QLatin1Char('\''), QLatin1String("''"));
    QSqlQuery l_query(db);
    if (!l_query.exec(QStringLiteral("VACUUM INTO '%1'").arg(l_quoted))) {
        qCCritical(akashiDb).noquote() << "The database could not be copied to" << l_copy << "before the update, so nothing was changed:" << l_query.lastError().text();
        return false;
    }
    qCInfo(akashiDb).noquote() << "Copied the database to" << l_copy << "before the update. An older server needs this copy.";
    return true;
}

bool DbManager::convertBans(QSqlDatabase &f_db) const
{
    QList<BanInfo> l_bans;
    QSqlQuery l_query(f_db);
    if (!l_query.exec(QStringLiteral("SELECT * FROM bans"))) {
        return false;
    }
    while (l_query.next()) {
        l_bans.append(readBan(l_query));
    }

    // A ban without an address can get the IPID of another one of the person.
    QHash<QString, QSet<QString>> l_new_ipids;
    for (const BanInfo &l_ban : std::as_const(l_bans)) {
        if (!l_ban.ip.isNull() && !l_ban.ipid.isEmpty()) {
            l_new_ipids[l_ban.ipid].insert(fullIpidOf(l_ban.ip));
        }
    }
    int l_converted = 0;
    QStringList l_without_effect;
    const QDateTime l_now = QDateTime::currentDateTime();
    l_query.prepare(QStringLiteral("UPDATE bans SET IPID = ? WHERE ID = ?"));
    for (const BanInfo &l_ban : std::as_const(l_bans)) {
        const QSet<QString> l_known = l_new_ipids.value(l_ban.ipid);
        if (l_ban.ip.isNull() && l_known.size() != 1) {
            if (l_ban.hdid.isEmpty() && (l_ban.isPermanent() || l_ban.until() > l_now)) {
                l_without_effect.append(QString::number(l_ban.id));
            }
            continue;
        }
        l_query.bindValue(0, l_ban.ip.isNull() ? *l_known.begin() : fullIpidOf(l_ban.ip));
        l_query.bindValue(1, l_ban.id);
        if (!l_query.exec()) {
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

DbManager::BanInfo DbManager::databaseErrorBan()
{
    BanInfo ban;
    ban.id = -1;
    ban.reason = QStringLiteral("The ban list could not be checked. Try again later.");
    // A zero duration from now renders as an "Until" of the present moment,
    // telling the client the refusal is transient, not a real ban.
    ban.time = static_cast<unsigned long>(QDateTime::currentSecsSinceEpoch());
    ban.duration = 0;
    return ban;
}

std::pair<bool, DbManager::BanInfo> DbManager::queryBan(const QString &f_condition, const QStringList &f_values, const char *f_what)
{
    QSqlQuery query(db);
    query.prepare(QStringLiteral("SELECT * FROM BANS WHERE %1 ORDER BY TIME DESC").arg(f_condition));
    for (const QString &l_value : f_values) {
        query.addBindValue(l_value);
    }
    if (!query.exec()) {
        // Fail closed: a failed lookup must not read as "not banned", or a
        // database outage silently readmits every banned player.
        qCWarning(akashiDb) << "Ban check failed for" << f_what << f_values.first() << ":" << query.lastError().text();
        return {true, databaseErrorBan()};
    }
    // Every ban is checked, an older ban can still be active while newer ones expired.
    BanInfo ban;
    while (query.next()) {
        ban = readBan(query);
        if (ban.isPermanent())
            return {true, ban};
        unsigned long current_time = QDateTime::currentSecsSinceEpoch();
        if (ban.time + ban.duration > current_time)
            return {true, ban};
    }
    return {false, ban};
}

std::pair<bool, DbManager::BanInfo> DbManager::isIPBanned(QString ipid)
{
    return queryBan(whereIpid(ipid), {ipid, shortIpid(ipid)}, "ipid");
}

std::pair<bool, DbManager::BanInfo> DbManager::isHDIDBanned(QString hdid)
{
    return queryBan(QStringLiteral("HDID = ?"), {hdid}, "hdid");
}

QList<int> DbManager::entriesOfBan(int f_id)
{
    const QList<BanInfo> l_asked = banInfo(QStringLiteral("banid"), QString::number(f_id));
    if (l_asked.isEmpty()) {
        return {};
    }
    // One ban is stored at one moment, and its entries have the address or
    // the computer in common.
    QSqlQuery l_query(db);
    l_query.prepare(QStringLiteral("SELECT * FROM bans WHERE TIME = ?"));
    l_query.addBindValue(QVariant::fromValue<qulonglong>(l_asked.first().time));
    execLogged(l_query, "ban entries lookup");
    QList<BanInfo> l_others;
    while (l_query.next()) {
        l_others.append(readBan(l_query));
    }
    QList<BanInfo> l_found = l_asked;
    const auto l_belongs = [&](const BanInfo &f_ban) {
        return std::any_of(l_found.begin(), l_found.end(), [&](const BanInfo &f_other) {
            return f_ban.moderator == f_other.moderator && (f_ban.ipid == f_other.ipid || (!f_ban.hdid.isEmpty() && f_ban.hdid == f_other.hdid));
        });
    };
    QList<int> l_ids{f_id};
    for (bool l_has_grown = true; l_has_grown;) {
        l_has_grown = false;
        for (const BanInfo &l_ban : std::as_const(l_others)) {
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

QList<DbManager::BanInfo> DbManager::recentBans()
{
    QList<BanInfo> return_list;
    QSqlQuery query(db);
    query.prepare("SELECT * FROM BANS ORDER BY TIME DESC LIMIT 5");
    query.setForwardOnly(true);
    execLogged(query, "recent bans lookup");
    while (query.next()) {
        return_list.append(readBan(query));
    }
    std::reverse(return_list.begin(), return_list.end());
    return return_list;
}

std::optional<int> DbManager::addBan(BanInfo ban)
{
    QSqlQuery query(db);
    query.prepare("INSERT INTO BANS(IPID, HDID, IP, TIME, REASON, DURATION, MODERATOR) VALUES(?, ?, ?, ?, ?, ?, ?)");
    query.addBindValue(storedIpid(ban.ipid, ban.full_ipid));
    query.addBindValue(ban.hdid);
    query.addBindValue(ban.ip.toString());
    query.addBindValue(QVariant::fromValue<qulonglong>(ban.time));
    query.addBindValue(ban.reason);
    query.addBindValue(ban.duration);
    query.addBindValue(ban.moderator);
    if (!execLogged(query, "ban insert")) {
        return std::nullopt;
    }
    return query.lastInsertId().toInt();
}

bool DbManager::knowsHwid(const QString &f_hwid)
{
    return !banInfo("hdid", f_hwid).isEmpty() || !sanctionsForIdentity({}, f_hwid, 0).isEmpty();
}

bool DbManager::invalidateBan(int id)
{
    const QList<int> l_ids = entriesOfBan(id);
    bool l_is_done = !l_ids.isEmpty();
    for (const int l_id : l_ids) {
        l_is_done = updateBan(l_id, QStringLiteral("duration"), 0) && l_is_done;
    }
    return l_is_done;
}

bool DbManager::createUser(QString f_username, QByteArray f_salt, QString f_password, QString f_acl)
{
    QSqlQuery username_exists(db);
    username_exists.prepare("SELECT ACL FROM users WHERE USERNAME = ?");
    username_exists.addBindValue(f_username);
    // A failed existence check must not fall through to the insert; it
    // could double an existing user the check just failed to see.
    if (!execLogged(username_exists, "user existence check"))
        return false;

    if (username_exists.first())
        return false;

    QSqlQuery query(db);

    QString salted_password = CryptoHelper::hash_password(f_salt, f_password);

    query.prepare("INSERT INTO users(USERNAME, SALT, PASSWORD, ACL) VALUES(?, ?, ?, ?)");
    query.addBindValue(f_username);
    query.addBindValue(f_salt.toHex());
    query.addBindValue(salted_password);
    query.addBindValue(f_acl);
    return execLogged(query, "user insert");
}

bool DbManager::deleteUser(QString username)
{
    if (username == "root") {
        // To prevent lockout scenarios where an admin may accidentally delete root.
        return false;
    }

    {
        QSqlQuery username_exists(db);
        username_exists.prepare("SELECT EXISTS(SELECT USERNAME FROM users WHERE USERNAME = ?)");
        username_exists.addBindValue(username);
        if (!execLogged(username_exists, "user existence check"))
            return false;
        username_exists.first();
        // If EXISTS can't find a record, it returns 0.
        if (username_exists.value(0).toInt() == 0)
            // We were unable to locate an entry with this name.
            return false;
    }
    {
        QSqlQuery username_delete(db);
        username_delete.prepare("DELETE FROM users WHERE USERNAME = ?");
        username_delete.addBindValue(username);
        return execLogged(username_delete, "user delete");
    }
}

QString DbManager::acl(QString moderator_name)
{
    if (moderator_name == "")
        return 0;
    QSqlQuery query(db);
    query.prepare("SELECT ACL FROM users WHERE USERNAME = ?");
    query.addBindValue(moderator_name);
    if (!execLogged(query, "acl lookup"))
        return 0;
    if (!query.first())
        return 0;
    return query.value(0).toString();
}

bool DbManager::authenticate(QString username, QString password)
{
    QSqlQuery query(db);
    query.prepare("SELECT SALT, PASSWORD FROM users WHERE USERNAME = ?");
    query.addBindValue(username);
    if (!execLogged(query, "credential lookup"))
        return false;
    if (!query.first())
        return false;
    QString salt = query.value(0).toString();
    QString stored_pass = query.value(1).toString();

    QString salted_password = CryptoHelper::hash_password(QByteArray::fromHex(salt.toUtf8()), password);

    const bool l_matches = CryptoHelper::constantTimeEquals(salted_password, stored_pass);

    // Update old-style hashes to new ones on the fly
    if (QByteArray::fromHex(salt.toUtf8()).size() < CryptoHelper::pbkdf2_salt_len && l_matches) {
        updatePassword(username, password);
    }

    return l_matches;
}

std::optional<DbManager::Credentials> DbManager::fetchCredentials(const QString &f_username)
{
    QSqlQuery l_query(db);
    l_query.prepare("SELECT SALT, PASSWORD, ACL FROM users WHERE USERNAME = ?");
    l_query.addBindValue(f_username);
    if (!execLogged(l_query, "credential lookup"))
        return std::nullopt;
    if (!l_query.first())
        return std::nullopt;
    return Credentials{l_query.value(0).toString(), l_query.value(1).toString(), l_query.value(2).toString()};
}

bool DbManager::updateACL(QString f_username, QString f_acl)
{
    QSqlQuery l_username_exists(db);
    l_username_exists.prepare("SELECT ACL FROM users WHERE USERNAME = ?");
    l_username_exists.addBindValue(f_username);
    if (!execLogged(l_username_exists, "user existence check"))
        return false;

    if (!l_username_exists.first())
        return false;

    QSqlQuery l_update_acl(db);
    l_update_acl.prepare("UPDATE users SET ACL = ? WHERE USERNAME = ?");
    l_update_acl.addBindValue(f_acl);
    l_update_acl.addBindValue(f_username);
    return execLogged(l_update_acl, "acl update");
}

QStringList DbManager::users()
{
    QStringList users;

    QSqlQuery query(db);
    query.prepare("SELECT USERNAME FROM users ORDER BY ID");
    execLogged(query, "user list lookup");
    while (query.next()) {
        users.append(query.value(0).toString());
    }

    return users;
}

QList<DbManager::BanInfo> DbManager::banInfo(QString lookup_type, QString id)
{
    QList<BanInfo> return_list;
    QSqlQuery query(db);
    QList<BanInfo> invalid;
    if (lookup_type == "banid") {
        query.prepare("SELECT * FROM BANS WHERE ID = ?");
    }
    else if (lookup_type == "hdid") {
        query.prepare("SELECT * FROM BANS WHERE HDID = ?");
    }
    else if (lookup_type == "ipid") {
        query.prepare("SELECT * FROM BANS WHERE " + whereIpid(id));
        query.addBindValue(shortIpid(id));
    }
    else {
        qCritical("Invalid ban lookup type!");
        return invalid;
    }
    query.addBindValue(id);
    query.setForwardOnly(true);
    execLogged(query, "ban info lookup");
    while (query.next()) {
        return_list.append(readBan(query));
    }
    std::reverse(return_list.begin(), return_list.end());
    return return_list;
}

bool DbManager::updateBan(int ban_id, QString field, QVariant updated_info)
{
    QSqlQuery query(db);
    if (field == "reason") {
        query.prepare("UPDATE bans SET REASON = ? WHERE ID = ?");
        query.addBindValue(updated_info.toString());
    }
    else if (field == "duration") {
        query.prepare("UPDATE bans SET DURATION = ? WHERE ID = ?");
        query.addBindValue(updated_info.toLongLong());
    }
    query.addBindValue(ban_id);
    return execLogged(query, "ban update") && query.numRowsAffected() > 0;
}

bool DbManager::updatePassword(QString username, QString password)
{
    QByteArray salt = CryptoHelper::randbytes(16);
    QString salted_password = CryptoHelper::hash_password(salt, password);

    QSqlQuery query(db);
    query.prepare("UPDATE users SET PASSWORD = ?, SALT = ? WHERE USERNAME = ?");
    query.addBindValue(salted_password);
    query.addBindValue(salt.toHex());
    query.addBindValue(username);
    return execLogged(query, "password update") && query.numRowsAffected() > 0;
}

int DbManager::checkVersion()
{
    QSqlQuery query(db);
    query.prepare("PRAGMA user_version");
    execLogged(query, "schema version check");
    if (query.first()) {
        return query.value(0).toInt();
    }
    else {
        return 0;
    }
}

static bool hasColumn(QSqlDatabase &f_db, const QString &f_table, const QString &f_column)
{
    return f_db.record(f_table).contains(f_column);
}

bool DbManager::updateDB(int current_version)
{
    struct Step
    {
        int to_version;
        std::function<bool(QSqlDatabase &)> run;
    };
    const QList<Step> l_steps = {
        {1, [](QSqlDatabase &f_db) {
             return hasColumn(f_db, QStringLiteral("bans"), QStringLiteral("MODERATOR")) ||
                    QSqlQuery(f_db).exec("ALTER TABLE bans ADD COLUMN MODERATOR TEXT");
         }},
        {2, [](QSqlDatabase &f_db) {
             return QSqlQuery(f_db).exec("UPDATE users SET ACL = 'SUPER' WHERE USERNAME = 'root'");
         }},
        // The ban checks run on every connection; without these they scan the whole table.
        {3, [](QSqlDatabase &f_db) {
             return QSqlQuery(f_db).exec("CREATE INDEX IF NOT EXISTS bans_ipid_time ON bans(IPID, TIME)") &&
                    QSqlQuery(f_db).exec("CREATE INDEX IF NOT EXISTS bans_hdid_time ON bans(HDID, TIME)") &&
                    QSqlQuery(f_db).exec("CREATE INDEX IF NOT EXISTS bans_ip ON bans(IP)") &&
                    QSqlQuery(f_db).exec("CREATE INDEX IF NOT EXISTS users_username ON users(USERNAME)");
         }},
        // Timed sanctions outlive sessions: stored here, applied on connect, lifted by the scheduler.
        {4, [](QSqlDatabase &f_db) {
             return QSqlQuery(f_db).exec("CREATE TABLE IF NOT EXISTS sanctions ('ID' INTEGER, 'IPID' TEXT NOT NULL, 'SANCTION' TEXT NOT NULL, 'MODERATOR' TEXT, 'ISSUED' INTEGER, 'EXPIRES' INTEGER NOT NULL, PRIMARY KEY('ID' AUTOINCREMENT), UNIQUE('IPID', 'SANCTION'))");
         }},
        // Untimed sanctions are stored too (EXPIRES -1), matched by HWID as
        // well, with a payload column for list-carrying ones (charcurse). The
        // columns are already there when the constructor made the table.
        {5, [](QSqlDatabase &f_db) {
             for (const QString &l_column : {QStringLiteral("HWID"), QStringLiteral("DATA")}) {
                 if (!hasColumn(f_db, QStringLiteral("sanctions"), l_column) &&
                     !QSqlQuery(f_db).exec(QStringLiteral("ALTER TABLE sanctions ADD COLUMN %1 TEXT NOT NULL DEFAULT ''").arg(l_column))) {
                     return false;
                 }
             }
             return true;
         }},
        // IPIDs are made with a key now. loadIpidKey() makes it and converts the
        // bans. Punishments are short-lived, so they stay as they are and are
        // only found by the hardware id.
        {6, [](QSqlDatabase &) { return true; }},
    };
    for (const Step &l_step : l_steps) {
        // A later step may need what this one was to do, so the first failure ends it.
        if (l_step.to_version > current_version && !akashi::DatabaseService::applyMigration(db, l_step.to_version, l_step.run)) {
            return false;
        }
    }
    return true;
}

void DbManager::upsertSanction(const SanctionInfo &f_sanction)
{
    // One that was stored with only the end of the IPID is the same one.
    removeSanction(storedIpid(f_sanction.ipid, f_sanction.full_ipid), f_sanction.sanction);

    QSqlQuery query(db);
    query.prepare("INSERT INTO sanctions(IPID, SANCTION, MODERATOR, ISSUED, EXPIRES, HWID, DATA) VALUES(?, ?, ?, ?, ?, ?, ?) "
                  "ON CONFLICT(IPID, SANCTION) DO UPDATE SET MODERATOR = excluded.MODERATOR, ISSUED = excluded.ISSUED, EXPIRES = excluded.EXPIRES, HWID = excluded.HWID, DATA = excluded.DATA");
    query.addBindValue(storedIpid(f_sanction.ipid, f_sanction.full_ipid));
    query.addBindValue(f_sanction.sanction);
    query.addBindValue(f_sanction.moderator);
    query.addBindValue(f_sanction.issued);
    query.addBindValue(f_sanction.expires);
    // A null QString binds as SQL NULL, which the NOT NULL columns
    // refuse; an absent identifier or payload is the empty string.
    query.addBindValue(f_sanction.hwid.isNull() ? QStringLiteral("") : f_sanction.hwid);
    query.addBindValue(f_sanction.data.isNull() ? QStringLiteral("") : f_sanction.data);
    execLogged(query, "sanction upsert");
}

void DbManager::removeSanction(const QString &f_ipid, const QString &f_sanction)
{
    QSqlQuery query(db);
    query.prepare("DELETE FROM sanctions WHERE " + whereIpid(f_ipid) + " AND SANCTION = ?");
    query.addBindValue(f_ipid);
    query.addBindValue(shortIpid(f_ipid));
    query.addBindValue(f_sanction);
    execLogged(query, "sanction delete");
}

static QList<DbManager::SanctionInfo> readSanctions(QSqlQuery &query)
{
    QList<DbManager::SanctionInfo> sanctions;
    while (query.next()) {
        DbManager::SanctionInfo sanction;
        sanction.ipid = DbManager::shortIpid(query.value(0).toString());
        sanction.sanction = query.value(1).toString();
        sanction.moderator = query.value(2).toString();
        sanction.issued = query.value(3).toLongLong();
        sanction.expires = query.value(4).toLongLong();
        sanction.hwid = query.value(5).toString();
        sanction.data = query.value(6).toString();
        sanctions.append(sanction);
    }
    return sanctions;
}

QList<DbManager::SanctionInfo> DbManager::sanctionsFor(const QString &f_ipid, qint64 f_now)
{
    QSqlQuery query(db);
    query.prepare("SELECT IPID, SANCTION, MODERATOR, ISSUED, EXPIRES, HWID, DATA FROM sanctions WHERE " + whereIpid(f_ipid) + " AND (EXPIRES < 0 OR EXPIRES > ?)");
    query.addBindValue(f_ipid);
    query.addBindValue(shortIpid(f_ipid));
    query.addBindValue(f_now);
    execLogged(query, "sanction lookup");
    return readSanctions(query);
}

QList<DbManager::SanctionInfo> DbManager::sanctionsForIdentity(const QString &f_ipid, const QString &f_hwid, qint64 f_now)
{
    if (f_hwid.isEmpty()) {
        return sanctionsFor(f_ipid, f_now);
    }
    QSqlQuery query(db);
    query.prepare("SELECT IPID, SANCTION, MODERATOR, ISSUED, EXPIRES, HWID, DATA FROM sanctions WHERE (" + whereIpid(f_ipid) + " OR HWID = ?) AND (EXPIRES < 0 OR EXPIRES > ?)");
    query.addBindValue(f_ipid);
    query.addBindValue(shortIpid(f_ipid));
    query.addBindValue(f_hwid);
    query.addBindValue(f_now);
    execLogged(query, "sanction lookup");
    return readSanctions(query);
}

std::optional<DbManager::SanctionInfo> DbManager::sanctionRow(const QString &f_ipid, const QString &f_sanction)
{
    QSqlQuery query(db);
    query.prepare("SELECT IPID, SANCTION, MODERATOR, ISSUED, EXPIRES, HWID, DATA FROM sanctions WHERE " + whereIpid(f_ipid) + " AND SANCTION = ?");
    query.addBindValue(f_ipid);
    query.addBindValue(shortIpid(f_ipid));
    query.addBindValue(f_sanction);
    execLogged(query, "sanction lookup");
    const QList<SanctionInfo> l_rows = readSanctions(query);
    if (l_rows.isEmpty()) {
        return std::nullopt;
    }
    return l_rows.first();
}

QList<DbManager::SanctionInfo> DbManager::allSanctions()
{
    QSqlQuery query(db);
    query.prepare("SELECT IPID, SANCTION, MODERATOR, ISSUED, EXPIRES, HWID, DATA FROM sanctions");
    execLogged(query, "sanction lookup");
    return readSanctions(query);
}

DbManager::~DbManager()
{
    db.close();
}
