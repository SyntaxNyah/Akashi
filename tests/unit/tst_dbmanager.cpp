// AI-generated: written by Claude.
#include "core/database_service.h"
#include "core/db_manager.h"

#include <QRegularExpression>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTest>

namespace tests {
namespace unittests {

class tst_DbManager : public QObject
{
    Q_OBJECT

  private Q_SLOTS:
    void olderActiveBanStillCounts();
    void banChecksFailClosedWhenTheQueryFails();
    void userWritesFailClosedWhenTheQueryFails();
    void lookupsAreIndexed();
    void sanctionsStoreAndExpire();
    void untimedSanctionsHoldUntilLifted();
    void sanctionsMatchByHwid();
    void oldSanctionTablesGainTheNewColumns();
    void changesSayWhetherAnythingChanged();
    void aFailedUpdateStopsThere();
    void oldBansGetTheNewIpids();
    void aNewerDatabaseIsLeftAlone();
    void ipidsAreTheSameOnEveryRoute();
    void theWholeIpidDecides();
    void aBanEndsWithAllItsEntries();
};

void tst_DbManager::olderActiveBanStillCounts()
{
    QSqlDatabase l_database = QSqlDatabase::addDatabase("QSQLITE", "test_db");
    l_database.setDatabaseName(":memory:");
    QVERIFY(l_database.open());
    DbManager l_manager(l_database);

    const unsigned long l_now = QDateTime::currentDateTime().toSecsSinceEpoch();

    // An old permanent ban, followed by a newer ban that already expired.
    DbManager::BanInfo l_permanent;
    l_permanent.ipid = "1234";
    l_permanent.time = l_now - 1000;
    l_permanent.duration = -2;
    l_manager.addBan(l_permanent);

    DbManager::BanInfo l_expired;
    l_expired.ipid = "1234";
    l_expired.time = l_now - 100;
    l_expired.duration = 10;
    l_manager.addBan(l_expired);

    // The permanent ban must still apply even though the newest ban expired.
    const auto l_result = l_manager.isIPBanned("1234");
    QCOMPARE(l_result.first, true);
    QCOMPARE(l_result.second.duration, -2);
}

// A ban lookup whose query fails must read as banned, not as "no ban found" -
// otherwise a database outage silently readmits every banned player.
void tst_DbManager::banChecksFailClosedWhenTheQueryFails()
{
    QSqlDatabase l_database = QSqlDatabase::addDatabase("QSQLITE", "test_db_fail_closed");
    l_database.setDatabaseName(":memory:");
    QVERIFY(l_database.open());
    DbManager l_manager(l_database);

    // Breaking the schema out from under the manager makes every ban SELECT fail.
    QSqlQuery l_break(l_database);
    QVERIFY(l_break.exec("DROP TABLE bans"));

    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("Ban check failed for ipid")));
    const auto l_ip_result = l_manager.isIPBanned("1234");
    QCOMPARE(l_ip_result.first, true);
    QVERIFY(l_ip_result.second.reason.contains(QStringLiteral("could not be checked")));

    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("Ban check failed for hdid")));
    const auto l_hdid_result = l_manager.isHDIDBanned("abcd");
    QCOMPARE(l_hdid_result.first, true);
    QVERIFY(l_hdid_result.second.reason.contains(QStringLiteral("could not be checked")));
}

void tst_DbManager::userWritesFailClosedWhenTheQueryFails()
{
    QSqlDatabase l_database = QSqlDatabase::addDatabase("QSQLITE", "test_db_user_fail_closed");
    l_database.setDatabaseName(":memory:");
    QVERIFY(l_database.open());
    DbManager l_manager(l_database);

    // Breaking the schema out from under the manager makes every user query fail.
    QSqlQuery l_break(l_database);
    QVERIFY(l_break.exec("DROP TABLE users"));

    // A failed existence check must report failure, not fall through to the
    // insert and claim success.
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("user existence check failed")));
    QVERIFY(!l_manager.createUser("mod", QByteArray(16, 'a'), "hunter2!A", "MOD"));

    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("password update failed")));
    QVERIFY(!l_manager.updatePassword("mod", "hunter3!A"));

    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("user existence check failed")));
    QVERIFY(!l_manager.updateACL("mod", "MOD"));

    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("user existence check failed")));
    QVERIFY(!l_manager.deleteUser("mod"));
}

void tst_DbManager::lookupsAreIndexed()
{
    QSqlDatabase l_database = QSqlDatabase::addDatabase("QSQLITE", "test_db_indexes");
    l_database.setDatabaseName(":memory:");
    QVERIFY(l_database.open());
    DbManager l_manager(l_database);

    // The migrations must end at the current version with every lookup index in place.
    QCOMPARE(akashi::DatabaseService::schemaVersion(l_database), DB_VERSION);

    QStringList l_indexes;
    QSqlQuery l_query(l_database);
    l_query.exec("SELECT name FROM sqlite_master WHERE type = 'index'");
    while (l_query.next()) {
        l_indexes.append(l_query.value(0).toString());
    }
    QVERIFY(l_indexes.contains("bans_ipid_time"));
    QVERIFY(l_indexes.contains("bans_hdid_time"));
    QVERIFY(l_indexes.contains("bans_ip"));
    QVERIFY(l_indexes.contains("users_username"));
}

void tst_DbManager::sanctionsStoreAndExpire()
{
    QSqlDatabase l_database = QSqlDatabase::addDatabase("QSQLITE", "test_db_sanctions");
    l_database.setDatabaseName(":memory:");
    QVERIFY(l_database.open());
    DbManager l_manager(l_database);

    const qint64 l_now = QDateTime::currentSecsSinceEpoch();
    l_manager.upsertSanction({"1234", "muted", "moderator", l_now, l_now + 600});
    l_manager.upsertSanction({"1234", "gimped", "moderator", l_now, l_now - 5});
    l_manager.upsertSanction({"5678", "muted", "moderator", l_now, l_now + 600});

    // Only the still-active sanctions of the asked-for IPID come back.
    QList<DbManager::SanctionInfo> l_active = l_manager.sanctionsFor("1234", l_now);
    QCOMPARE(l_active.size(), 1);
    QCOMPARE(l_active.first().sanction, QStringLiteral("muted"));
    QCOMPARE(l_active.first().expires, l_now + 600);

    // Storing the same pair again replaces instead of stacking.
    l_manager.upsertSanction({"1234", "muted", "another moderator", l_now, l_now + 1200});
    l_active = l_manager.sanctionsFor("1234", l_now);
    QCOMPARE(l_active.size(), 1);
    QCOMPARE(l_active.first().expires, l_now + 1200);
    QCOMPARE(l_active.first().moderator, QStringLiteral("another moderator"));

    // The boot pass sees everything, the expired row included.
    QCOMPARE(l_manager.allSanctions().size(), 3);

    l_manager.removeSanction("1234", "muted");
    QCOMPARE(l_manager.sanctionsFor("1234", l_now).size(), 0);
    QCOMPARE(l_manager.allSanctions().size(), 2);
}

void tst_DbManager::untimedSanctionsHoldUntilLifted()
{
    QSqlDatabase l_database = QSqlDatabase::addDatabase("QSQLITE", "test_db_untimed");
    l_database.setDatabaseName(":memory:");
    QVERIFY(l_database.open());
    DbManager l_manager(l_database);

    const qint64 l_now = QDateTime::currentSecsSinceEpoch();

    // An untimed sanction stores -1 and stays in force at any moment,
    // however far in the future the check runs.
    l_manager.upsertSanction({"1234", "muted", "moderator", l_now, -1});
    QCOMPARE(l_manager.sanctionsFor("1234", l_now).size(), 1);
    QCOMPARE(l_manager.sanctionsFor("1234", l_now + 1000000).size(), 1);

    // The payload column survives the round trip - the charcurse list.
    l_manager.upsertSanction({"1234", "charcurse", "moderator", l_now, -1, "", "Phoenix,Edgeworth"});
    const auto l_row = l_manager.sanctionRow("1234", "charcurse");
    QVERIFY(l_row.has_value());
    QCOMPARE(l_row->data, QStringLiteral("Phoenix,Edgeworth"));
    QCOMPARE(l_row->expires, qint64(-1));
    QVERIFY(!l_manager.sanctionRow("1234", "gimped").has_value());

    // A later timed apply replaces the untimed row, and lifting clears it.
    l_manager.upsertSanction({"1234", "muted", "moderator", l_now, l_now + 600});
    QCOMPARE(l_manager.sanctionRow("1234", "muted")->expires, l_now + 600);
    l_manager.removeSanction("1234", "muted");
    QVERIFY(!l_manager.sanctionRow("1234", "muted").has_value());
}

void tst_DbManager::sanctionsMatchByHwid()
{
    QSqlDatabase l_database = QSqlDatabase::addDatabase("QSQLITE", "test_db_hwid");
    l_database.setDatabaseName(":memory:");
    QVERIFY(l_database.open());
    DbManager l_manager(l_database);

    const qint64 l_now = QDateTime::currentSecsSinceEpoch();
    l_manager.upsertSanction({"1234", "muted", "moderator", l_now, -1, "HW-A"});
    l_manager.upsertSanction({"5678", "gimped", "moderator", l_now, -1, "HW-B"});

    // A new IP (fresh IPID) with the sanctioned hardware still matches.
    QList<DbManager::SanctionInfo> l_matched = l_manager.sanctionsForIdentity("9999", "HW-A", l_now);
    QCOMPARE(l_matched.size(), 1);
    QCOMPARE(l_matched.first().sanction, QStringLiteral("muted"));

    // Matching by both identifiers returns the row once, not twice.
    QCOMPARE(l_manager.sanctionsForIdentity("1234", "HW-A", l_now).size(), 1);

    // No hardware id known yet falls back to the IPID check, and an
    // empty stored HWID never matches anybody by hardware.
    QCOMPARE(l_manager.sanctionsForIdentity("1234", "", l_now).size(), 1);
    l_manager.upsertSanction({"aaaa", "shaken", "moderator", l_now, -1, ""});
    QCOMPARE(l_manager.sanctionsForIdentity("bbbb", "HW-C", l_now).size(), 0);
}

void tst_DbManager::oldSanctionTablesGainTheNewColumns()
{
    QSqlDatabase l_database = QSqlDatabase::addDatabase("QSQLITE", "test_db_sanction_migration");
    l_database.setDatabaseName(":memory:");
    QVERIFY(l_database.open());

    // A version-4 database with the old five-column sanctions table and a
    // row already stored.
    QSqlQuery l_setup(l_database);
    QVERIFY(l_setup.exec("CREATE TABLE bans ('ID' INTEGER, 'IPID' TEXT, 'HDID' TEXT, 'IP' TEXT, 'TIME' INTEGER, 'REASON' TEXT, 'DURATION' INTEGER, 'MODERATOR' TEXT, PRIMARY KEY('ID' AUTOINCREMENT))"));
    QVERIFY(l_setup.exec("CREATE TABLE users ('ID' INTEGER, 'USERNAME' TEXT, 'SALT' TEXT, 'PASSWORD' TEXT, 'ACL' TEXT, PRIMARY KEY('ID' AUTOINCREMENT))"));
    QVERIFY(l_setup.exec("CREATE TABLE sanctions ('ID' INTEGER, 'IPID' TEXT NOT NULL, 'SANCTION' TEXT NOT NULL, 'MODERATOR' TEXT, 'ISSUED' INTEGER, 'EXPIRES' INTEGER NOT NULL, PRIMARY KEY('ID' AUTOINCREMENT), UNIQUE('IPID', 'SANCTION'))"));
    const qint64 l_now = QDateTime::currentSecsSinceEpoch();
    QVERIFY(l_setup.exec(QStringLiteral("INSERT INTO sanctions(IPID, SANCTION, MODERATOR, ISSUED, EXPIRES) VALUES('1234', 'muted', 'moderator', %1, %2)").arg(l_now).arg(l_now + 600)));
    QVERIFY(l_setup.exec("PRAGMA user_version = 4"));

    // Opening it migrates to the current version; the old row reads back
    // with empty new columns and the new shape stores fine.
    DbManager l_manager(l_database);
    QCOMPARE(akashi::DatabaseService::schemaVersion(l_database), DB_VERSION);
    const auto l_old_row = l_manager.sanctionRow("1234", "muted");
    QVERIFY(l_old_row.has_value());
    QCOMPARE(l_old_row->hwid, QString());
    QCOMPARE(l_old_row->data, QString());
    l_manager.upsertSanction({"5678", "charcurse", "moderator", l_now, -1, "HW-A", "Phoenix"});
    QCOMPARE(l_manager.sanctionsForIdentity("0000", "HW-A", l_now).size(), 1);
}

void tst_DbManager::changesSayWhetherAnythingChanged()
{
    QSqlDatabase l_database = QSqlDatabase::addDatabase("QSQLITE", "test_db_changes");
    l_database.setDatabaseName(":memory:");
    QVERIFY(l_database.open());
    DbManager l_manager(l_database);
    QVERIFY(l_manager.isReady());

    DbManager::BanInfo l_ban;
    l_ban.ipid = "1234";
    const std::optional<int> l_first = l_manager.addBan(l_ban);
    const std::optional<int> l_second = l_manager.addBan(l_ban);
    QVERIFY(l_first && l_second);
    QVERIFY(*l_first != *l_second);
    QVERIFY(l_manager.updateBan(*l_second, "reason", "new"));
    QCOMPARE(l_manager.banInfo("banid", QString::number(*l_second)).constFirst().reason, QStringLiteral("new"));
    QVERIFY(!l_manager.updateBan(999, "reason", "new"));

    QVERIFY(!l_manager.updatePassword("nobody", "password"));
    QVERIFY(l_manager.createUser("somebody", QByteArray(16, 'x'), "password", "NONE"));
    QVERIFY(l_manager.updatePassword("somebody", "another"));

    QVERIFY(QSqlQuery(l_database).exec("DROP TABLE bans"));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("ban insert failed"));
    QVERIFY(!l_manager.addBan(l_ban));
}

void tst_DbManager::aFailedUpdateStopsThere()
{
    QSqlDatabase l_database = QSqlDatabase::addDatabase("QSQLITE", "test_db_failed_update");
    l_database.setDatabaseName(":memory:");
    QVERIFY(l_database.open());
    // A bans table without the columns the third step builds its index on.
    QVERIFY(QSqlQuery(l_database).exec("CREATE TABLE bans ('ID' INTEGER)"));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("creating a lookup index failed"));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("creating a lookup index failed"));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("creating a lookup index failed"));
    QTest::ignoreMessage(QtCriticalMsg, QRegularExpression("migration to version 3 failed"));
    DbManager l_manager(l_database);
    QVERIFY(!l_manager.isReady());
    // The steps that worked stay, so the next start goes on from there.
    QCOMPARE(akashi::DatabaseService::schemaVersion(l_database), 2);
}

// A database file as version 5 left it.
static QSqlDatabase oldDatabase(const QString &f_path, const QString &f_name)
{
    QSqlDatabase l_database = QSqlDatabase::addDatabase("QSQLITE", f_name);
    l_database.setDatabaseName(f_path);
    l_database.open();
    QSqlQuery l_query(l_database);
    l_query.exec("CREATE TABLE bans ('ID' INTEGER, 'IPID' TEXT, 'HDID' TEXT, 'IP' TEXT, 'TIME' INTEGER, 'REASON' TEXT, 'DURATION' INTEGER, 'MODERATOR' TEXT, PRIMARY KEY('ID' AUTOINCREMENT))");
    l_query.exec("CREATE TABLE sanctions ('ID' INTEGER, 'IPID' TEXT NOT NULL, 'SANCTION' TEXT NOT NULL, 'MODERATOR' TEXT, 'ISSUED' INTEGER, 'EXPIRES' INTEGER NOT NULL, 'HWID' TEXT NOT NULL DEFAULT '', 'DATA' TEXT NOT NULL DEFAULT '', PRIMARY KEY('ID' AUTOINCREMENT), UNIQUE('IPID', 'SANCTION'))");
    l_query.exec("PRAGMA user_version = 5");
    return l_database;
}

void tst_DbManager::oldBansGetTheNewIpids()
{
    QTemporaryDir l_dir;
    QSqlDatabase l_database = oldDatabase(l_dir.filePath("akashi.db"), "test_db_old_bans");
    QSqlQuery l_query(l_database);
    const auto l_ban = [&](const QString &f_ipid, const QString &f_hwid, const QString &f_address) {
        l_query.prepare("INSERT INTO bans(IPID, HDID, IP, TIME, REASON, DURATION, MODERATOR) VALUES(?, ?, ?, 1000, 'spam', -2, 'mod')");
        l_query.addBindValue(f_ipid);
        l_query.addBindValue(f_hwid);
        l_query.addBindValue(f_address);
        QVERIFY(l_query.exec());
    };
    l_ban("a4885e0c", "one", "203.0.113.7");
    l_ban("eccfecc6", "two", "::ffff:203.0.113.7"); // the same person through another door
    l_ban("a4885e0c", "", "");                      // banned after they left
    l_ban("11111111", "", "");                      // nobody knows the address
    l_ban("22222222", "three", "");
    QVERIFY(l_query.exec("INSERT INTO sanctions(IPID, SANCTION, EXPIRES, HWID) VALUES('a4885e0c', 'muted', -1, 'one')"));

    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("stop nobody any more: 4 "));
    DbManager l_manager(l_database);
    QVERIFY(l_manager.isReady());
    const QString l_ipid = l_manager.fullIpidOf(QHostAddress("203.0.113.7"));
    // Also the one that was given after they left, by the end of the IPID.
    QCOMPARE(l_manager.banInfo("ipid", l_ipid).size(), 3);
    const QString l_short = DbManager::shortIpid(l_ipid);
    QCOMPARE(l_manager.banInfo("ipid", l_short).size(), 3);
    QCOMPARE(l_manager.banInfo("ipid", l_short).first().ipid, l_short);
    QVERIFY(l_manager.banInfo("ipid", "a4885e0c").isEmpty());
    // However they come now, they are the same person.
    for (const QString &l_address : {"::ffff:203.0.113.7", "2002:cb00:7107::5", "64:ff9b::203.0.113.7"}) {
        QVERIFY(l_manager.isIPBanned(l_manager.fullIpidOf(QHostAddress(l_address))).first);
    }
    QVERIFY(!l_manager.isIPBanned(l_manager.fullIpidOf(QHostAddress("203.0.113.8"))).first);
    QCOMPARE(l_manager.banInfo("ipid", "11111111").size(), 1);
    QVERIFY(l_manager.isHDIDBanned("three").first);
    // Punishments follow the computer.
    QCOMPARE(l_manager.sanctionsForIdentity(l_ipid, "new", 2000).size(), 0);
    QCOMPARE(l_manager.sanctionsForIdentity("ffffffffffffffffffffffffffffffff", "one", 2000).size(), 1);
    QCOMPARE(l_manager.sanctionsForIdentity("ffffffffffffffffffffffffffffffff", "new", 2000).size(), 0);

    // The copy is as it was before.
    QSqlDatabase l_copy = QSqlDatabase::addDatabase("QSQLITE", "test_db_copy");
    l_copy.setDatabaseName(l_dir.filePath("backups/before-version-6-akashi.db"));
    QVERIFY(QFile::exists(l_copy.databaseName()));
    QVERIFY(l_copy.open());
    QCOMPARE(akashi::DatabaseService::schemaVersion(l_copy), 5);
    QSqlQuery l_old("SELECT COUNT(*) FROM bans WHERE IPID = 'a4885e0c'", l_copy);
    QVERIFY(l_old.first());
    QCOMPARE(l_old.value(0).toInt(), 2);
    l_old.clear();
    l_copy.close();
}

void tst_DbManager::aNewerDatabaseIsLeftAlone()
{
    QSqlDatabase l_database = QSqlDatabase::addDatabase("QSQLITE", "test_db_newer");
    l_database.setDatabaseName(":memory:");
    QVERIFY(l_database.open());
    QVERIFY(QSqlQuery(l_database).exec("PRAGMA user_version = 99"));
    QTest::ignoreMessage(QtCriticalMsg, QRegularExpression("used by a newer one"));
    DbManager l_manager(l_database);
    QVERIFY(!l_manager.isReady());
    QVERIFY(l_database.tables().isEmpty());
}

void tst_DbManager::ipidsAreTheSameOnEveryRoute()
{
    QTemporaryDir l_dir;
    const auto l_open = [&](const QString &f_file, const QString &f_name) {
        QSqlDatabase l_database = QSqlDatabase::addDatabase("QSQLITE", f_name);
        l_database.setDatabaseName(l_dir.filePath(f_file));
        l_database.open();
        return l_database;
    };
    const QHostAddress l_address("203.0.113.7");
    QString l_ipid;
    {
        DbManager l_manager(l_open("one.db", "test_db_key_1"));
        QVERIFY(l_manager.isReady());
        l_ipid = l_manager.fullIpidOf(l_address);
        QCOMPARE(l_ipid.size(), 32);
        for (const char *l_same : {"::ffff:203.0.113.7", "2002:cb00:7107::5", "64:ff9b::203.0.113.7", "2001:0:4136:e378:8000:63bf:34ff:8ef8"}) {
            QCOMPARE(l_manager.fullIpidOf(QHostAddress(QString(l_same))), l_ipid);
        }
        DbManager::BanInfo l_ban{.ipid = DbManager::shortIpid(l_ipid), .ip = l_address, .hdid = "", .time = 1000, .reason = "", .duration = -2, .id = 0, .moderator = "", .full_ipid = l_ipid};
        QVERIFY(l_manager.addBan(l_ban));
    }
    // Not the plain hash that anybody can make, the same after a restart, and
    // another one on another server.
    QVERIFY(!l_ipid.endsWith("a4885e0c"));
    QCOMPARE(DbManager(l_open("one.db", "test_db_key_2")).fullIpidOf(l_address), l_ipid);
    QVERIFY(DbManager(l_open("two.db", "test_db_key_3")).fullIpidOf(l_address) != l_ipid);

    // With a new key the bans still hold.
    QSqlDatabase l_database = l_open("one.db", "test_db_key_4");
    QVERIFY(QSqlQuery(l_database).exec("DELETE FROM ipid_key"));
    DbManager l_manager(l_database);
    QVERIFY(l_manager.fullIpidOf(l_address) != l_ipid);
    QVERIFY(l_manager.isIPBanned(l_manager.fullIpidOf(l_address)).first);
}

void tst_DbManager::theWholeIpidDecides()
{
    QSqlDatabase l_database = QSqlDatabase::addDatabase("QSQLITE", "test_db_whole_ipid");
    l_database.setDatabaseName(":memory:");
    QVERIFY(l_database.open());
    DbManager l_manager(l_database);
    const QString l_banned = "68fecd3b63b272e813f600f1a4885e0c";
    const QString l_stranger = "000000000000000000000000a4885e0c";
    DbManager::BanInfo l_ban{.ipid = "a4885e0c", .ip = {}, .hdid = "", .time = 1000, .reason = "", .duration = -2, .id = 0, .moderator = "", .full_ipid = l_banned};
    const int l_id = *l_manager.addBan(l_ban);
    QVERIFY(l_manager.isIPBanned(l_banned).first);
    QVERIFY(!l_manager.isIPBanned(l_stranger).first);
    QCOMPARE(l_manager.banInfo("ipid", "a4885e0c").size(), 1);
    QVERIFY(l_manager.invalidateBan(l_id));

    // Only the end was typed, for somebody who is not here.
    l_ban.full_ipid.clear();
    QVERIFY(l_manager.addBan(l_ban));
    QVERIFY(l_manager.isIPBanned(l_banned).first);

    // A mute that was stored with the end is replaced, not doubled.
    l_manager.upsertSanction({"a4885e0c", "muted", "mod", 1000, -1, "", "", ""});
    l_manager.upsertSanction({"a4885e0c", "muted", "mod", 1000, 5000, "", "", l_banned});
    QCOMPARE(l_manager.allSanctions().size(), 1);
    QCOMPARE(l_manager.sanctionsFor(l_banned, 2000).size(), 1);
    QCOMPARE(l_manager.sanctionsFor(l_stranger, 2000).size(), 0);
    l_manager.removeSanction("a4885e0c", "muted");
    QVERIFY(l_manager.allSanctions().isEmpty());
}

void tst_DbManager::aBanEndsWithAllItsEntries()
{
    QSqlDatabase l_database = QSqlDatabase::addDatabase("QSQLITE", "test_db_entries");
    l_database.setDatabaseName(":memory:");
    QVERIFY(l_database.open());
    DbManager l_manager(l_database);
    const auto l_ban = [&](const QString &f_ipid, const QString &f_hwid, unsigned long f_time) {
        return *l_manager.addBan({.ipid = f_ipid, .ip = {}, .hdid = f_hwid, .time = f_time, .reason = "spam", .duration = -2, .id = 0, .moderator = "modbot"});
    };
    const int l_first = l_ban("aaa", "one", 1000);
    const int l_second = l_ban("aaa", "two", 1000);
    const int l_third = l_ban("bbb", "two", 1000);
    l_ban("ccc", "four", 1000); // somebody else at the same moment
    l_ban("aaa", "one", 2000);  // another ban
    QCOMPARE(l_manager.entriesOfBan(l_third), QList<int>({l_first, l_second, l_third}));
    QVERIFY(l_manager.invalidateBan(l_first));
    QVERIFY(!l_manager.isIPBanned("bbb").first);
    QVERIFY(l_manager.isIPBanned("ccc").first);
    QVERIFY(l_manager.isIPBanned("aaa").first);
    QVERIFY(!l_manager.invalidateBan(999));
}

}
}

QTEST_GUILESS_MAIN(tests::unittests::tst_DbManager)

#include "tst_dbmanager.moc"
