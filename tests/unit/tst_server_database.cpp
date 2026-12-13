// AI-generated: written by Claude.
#include "akashi/database.h"
#include "core/ipid.h"
#include "core/server_database.h"

#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTest>

namespace tests {
namespace unittests {

using namespace akashi;

class tst_ServerDatabase : public QObject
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

void tst_ServerDatabase::olderActiveBanStillCounts()
{
    const Database l_database = Database::open(":memory:");
    const ServerDatabase l_server(l_database);

    const qint64 l_now = QDateTime::currentDateTime().toSecsSinceEpoch();

    // An old permanent ban, followed by a newer ban that already expired.
    BanInfo l_permanent;
    l_permanent.ipid = "1234";
    l_permanent.time = l_now - 1000;
    l_permanent.duration = -2;
    l_server.bans.add(l_permanent);

    BanInfo l_expired;
    l_expired.ipid = "1234";
    l_expired.time = l_now - 100;
    l_expired.duration = 10;
    l_server.bans.add(l_expired);

    // The permanent ban must still apply even though the newest ban expired.
    const auto l_result = l_server.bans.activeByIpid("1234");
    QVERIFY(l_result);
    QCOMPARE(l_result->duration, -2);
}

// A ban lookup whose query fails must read as banned, not as "no ban found" -
// otherwise a database outage silently readmits every banned player.
void tst_ServerDatabase::banChecksFailClosedWhenTheQueryFails()
{
    const Database l_database = Database::open(":memory:");
    const ServerDatabase l_server(l_database);

    // Without the table every lookup fails.
    QVERIFY(l_database.change("DROP TABLE bans"));

    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("FROM bans WHERE .* failed")));
    const auto l_ip_result = l_server.bans.activeByIpid("1234");
    QVERIFY(l_ip_result);
    QVERIFY(l_ip_result->reason.contains(QStringLiteral("could not be checked")));

    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("FROM bans WHERE HDID = \\? .* failed")));
    const auto l_hdid_result = l_server.bans.activeByHwid("abcd");
    QVERIFY(l_hdid_result);
    QVERIFY(l_hdid_result->reason.contains(QStringLiteral("could not be checked")));
}

void tst_ServerDatabase::userWritesFailClosedWhenTheQueryFails()
{
    const Database l_database = Database::open(":memory:");
    const ServerDatabase l_server(l_database);

    // Without the table every statement fails.
    QVERIFY(l_database.change("DROP TABLE users"));

    // A failed existence check must report failure, not fall through to the
    // insert and claim success.
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("SELECT ID FROM users .* failed")));
    QVERIFY(!l_server.accounts.create("mod", "hunter2!A", "MOD"));

    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("UPDATE users SET PASSWORD .* failed")));
    QVERIFY(!l_server.accounts.setPassword("mod", "hunter3!A"));

    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("UPDATE users SET ACL .* failed")));
    QVERIFY(!l_server.accounts.setRole("mod", "MOD"));

    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("DELETE FROM users .* failed")));
    QVERIFY(!l_server.accounts.remove("mod"));
}

void tst_ServerDatabase::lookupsAreIndexed()
{
    const Database l_database = Database::open(":memory:");
    const ServerDatabase l_server(l_database);

    // The migrations must end at the current version with every lookup index in place.
    QCOMPARE(l_database.version(), ServerDatabase::VERSION);

    QStringList l_indexes;
    QVERIFY(l_database.readEach("SELECT name FROM sqlite_master WHERE type = 'index'", {}, [&l_indexes](const DatabaseRow &f_row) { l_indexes.append(f_row.value(0).toString()); }));
    QVERIFY(l_indexes.contains("bans_ipid_time"));
    QVERIFY(l_indexes.contains("bans_hdid_time"));
    QVERIFY(l_indexes.contains("bans_ip"));
    QVERIFY(l_indexes.contains("users_username"));
}

void tst_ServerDatabase::sanctionsStoreAndExpire()
{
    const Database l_database = Database::open(":memory:");
    const ServerDatabase l_server(l_database);

    const qint64 l_now = QDateTime::currentSecsSinceEpoch();
    l_server.sanctions.set({"1234", "muted", "moderator", l_now, l_now + 600});
    l_server.sanctions.set({"1234", "gimped", "moderator", l_now, l_now - 5});
    l_server.sanctions.set({"5678", "muted", "moderator", l_now, l_now + 600});

    // Only the still-active sanctions of the asked-for IPID come back.
    QList<SanctionInfo> l_active = l_server.sanctions.activeFor("1234", {}, l_now);
    QCOMPARE(l_active.size(), 1);
    QCOMPARE(l_active.first().sanction, QStringLiteral("muted"));
    QCOMPARE(l_active.first().expires, l_now + 600);

    // Storing the same pair again replaces instead of stacking.
    l_server.sanctions.set({"1234", "muted", "another moderator", l_now, l_now + 1200});
    l_active = l_server.sanctions.activeFor("1234", {}, l_now);
    QCOMPARE(l_active.size(), 1);
    QCOMPARE(l_active.first().expires, l_now + 1200);
    QCOMPARE(l_active.first().moderator, QStringLiteral("another moderator"));

    // The boot pass sees everything, the expired row included.
    QCOMPARE(l_server.sanctions.all().size(), 3);

    l_server.sanctions.remove("1234", "muted");
    QCOMPARE(l_server.sanctions.activeFor("1234", {}, l_now).size(), 0);
    QCOMPARE(l_server.sanctions.all().size(), 2);
}

void tst_ServerDatabase::untimedSanctionsHoldUntilLifted()
{
    const Database l_database = Database::open(":memory:");
    const ServerDatabase l_server(l_database);

    const qint64 l_now = QDateTime::currentSecsSinceEpoch();

    // An untimed sanction stores -1 and stays in force at any moment,
    // however far in the future the check runs.
    l_server.sanctions.set({"1234", "muted", "moderator", l_now, -1});
    QCOMPARE(l_server.sanctions.activeFor("1234", {}, l_now).size(), 1);
    QCOMPARE(l_server.sanctions.activeFor("1234", {}, l_now + 1000000).size(), 1);

    // The payload column survives the round trip - the charcurse list.
    l_server.sanctions.set({"1234", "charcurse", "moderator", l_now, -1, "", "Phoenix,Edgeworth"});
    const auto l_row = l_server.sanctions.find("1234", "charcurse");
    QVERIFY(l_row.has_value());
    QCOMPARE(l_row->data, QStringLiteral("Phoenix,Edgeworth"));
    QCOMPARE(l_row->expires, qint64(-1));
    QVERIFY(!l_server.sanctions.find("1234", "gimped").has_value());

    // A later timed apply replaces the untimed row, and lifting clears it.
    l_server.sanctions.set({"1234", "muted", "moderator", l_now, l_now + 600});
    QCOMPARE(l_server.sanctions.find("1234", "muted")->expires, l_now + 600);
    l_server.sanctions.remove("1234", "muted");
    QVERIFY(!l_server.sanctions.find("1234", "muted").has_value());
}

void tst_ServerDatabase::sanctionsMatchByHwid()
{
    const Database l_database = Database::open(":memory:");
    const ServerDatabase l_server(l_database);

    const qint64 l_now = QDateTime::currentSecsSinceEpoch();
    l_server.sanctions.set({"1234", "muted", "moderator", l_now, -1, "HW-A"});
    l_server.sanctions.set({"5678", "gimped", "moderator", l_now, -1, "HW-B"});

    // A new IP (fresh IPID) with the sanctioned hardware still matches.
    QList<SanctionInfo> l_matched = l_server.sanctions.activeFor("9999", "HW-A", l_now);
    QCOMPARE(l_matched.size(), 1);
    QCOMPARE(l_matched.first().sanction, QStringLiteral("muted"));

    // Matching by both identifiers returns the row once, not twice.
    QCOMPARE(l_server.sanctions.activeFor("1234", "HW-A", l_now).size(), 1);

    // No hardware id known yet falls back to the IPID check, and an
    // empty stored HWID never matches anybody by hardware.
    QCOMPARE(l_server.sanctions.activeFor("1234", "", l_now).size(), 1);
    l_server.sanctions.set({"aaaa", "shaken", "moderator", l_now, -1, ""});
    QCOMPARE(l_server.sanctions.activeFor("bbbb", "HW-C", l_now).size(), 0);
}

void tst_ServerDatabase::oldSanctionTablesGainTheNewColumns()
{
    const Database l_database = Database::open(":memory:");

    // A version-4 database with the old five-column sanctions table and a
    // row already stored.
    QVERIFY(l_database.change("CREATE TABLE bans ('ID' INTEGER, 'IPID' TEXT, 'HDID' TEXT, 'IP' TEXT, 'TIME' INTEGER, 'REASON' TEXT, 'DURATION' INTEGER, 'MODERATOR' TEXT, PRIMARY KEY('ID' AUTOINCREMENT))"));
    QVERIFY(l_database.change("CREATE TABLE users ('ID' INTEGER, 'USERNAME' TEXT, 'SALT' TEXT, 'PASSWORD' TEXT, 'ACL' TEXT, PRIMARY KEY('ID' AUTOINCREMENT))"));
    QVERIFY(l_database.change("CREATE TABLE sanctions ('ID' INTEGER, 'IPID' TEXT NOT NULL, 'SANCTION' TEXT NOT NULL, 'MODERATOR' TEXT, 'ISSUED' INTEGER, 'EXPIRES' INTEGER NOT NULL, PRIMARY KEY('ID' AUTOINCREMENT), UNIQUE('IPID', 'SANCTION'))"));
    const qint64 l_now = QDateTime::currentSecsSinceEpoch();
    QVERIFY(l_database.change(QStringLiteral("INSERT INTO sanctions(IPID, SANCTION, MODERATOR, ISSUED, EXPIRES) VALUES('1234', 'muted', 'moderator', %1, %2)").arg(l_now).arg(l_now + 600)));
    QVERIFY(l_database.change("PRAGMA user_version = 4"));

    // Opening it migrates to the current version; the old row reads back
    // with empty new columns and the new shape stores fine.
    const ServerDatabase l_server(l_database);
    QCOMPARE(l_database.version(), ServerDatabase::VERSION);
    const auto l_old_row = l_server.sanctions.find("1234", "muted");
    QVERIFY(l_old_row.has_value());
    QCOMPARE(l_old_row->hwid, QString());
    QCOMPARE(l_old_row->data, QString());
    l_server.sanctions.set({"5678", "charcurse", "moderator", l_now, -1, "HW-A", "Phoenix"});
    QCOMPARE(l_server.sanctions.activeFor("0000", "HW-A", l_now).size(), 1);
}

void tst_ServerDatabase::changesSayWhetherAnythingChanged()
{
    const Database l_database = Database::open(":memory:");
    const ServerDatabase l_server(l_database);
    QVERIFY(l_server.isReady());

    BanInfo l_ban;
    l_ban.ipid = "1234";
    const std::optional<int> l_first = l_server.bans.add(l_ban);
    const std::optional<int> l_second = l_server.bans.add(l_ban);
    QVERIFY(l_first && l_second);
    QVERIFY(*l_first != *l_second);
    QVERIFY(l_server.bans.setReason(*l_second, "new"));
    QCOMPARE(l_server.bans.byId(*l_second)->reason, QStringLiteral("new"));
    QVERIFY(!l_server.bans.setReason(999, "new"));

    QVERIFY(!l_server.accounts.setPassword("nobody", "password"));
    QVERIFY(l_server.accounts.create("somebody", "password", "NONE"));
    QVERIFY(l_server.accounts.setPassword("somebody", "another"));

    QVERIFY(l_database.change("DROP TABLE bans"));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("INSERT INTO bans.* failed"));
    QVERIFY(!l_server.bans.add(l_ban));
}

void tst_ServerDatabase::aFailedUpdateStopsThere()
{
    const Database l_database = Database::open(":memory:");
    // A bans table without the columns the third step builds its index on.
    QVERIFY(l_database.change("CREATE TABLE bans ('ID' INTEGER)"));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("CREATE INDEX .* failed"));
    QTest::ignoreMessage(QtCriticalMsg, QRegularExpression("could not be updated to version 3"));
    const ServerDatabase l_server(l_database);
    QVERIFY(!l_server.isReady());
    // The steps that worked stay, so the next start goes on from there.
    QCOMPARE(l_database.version(), 2);
}

// A database file as version 5 left it.
static Database oldDatabase(const QString &f_path)
{
    const Database l_database = Database::open(f_path);
    l_database.change("CREATE TABLE bans ('ID' INTEGER, 'IPID' TEXT, 'HDID' TEXT, 'IP' TEXT, 'TIME' INTEGER, 'REASON' TEXT, 'DURATION' INTEGER, 'MODERATOR' TEXT, PRIMARY KEY('ID' AUTOINCREMENT))");
    l_database.change("CREATE TABLE sanctions ('ID' INTEGER, 'IPID' TEXT NOT NULL, 'SANCTION' TEXT NOT NULL, 'MODERATOR' TEXT, 'ISSUED' INTEGER, 'EXPIRES' INTEGER NOT NULL, 'HWID' TEXT NOT NULL DEFAULT '', 'DATA' TEXT NOT NULL DEFAULT '', PRIMARY KEY('ID' AUTOINCREMENT), UNIQUE('IPID', 'SANCTION'))");
    l_database.change("PRAGMA user_version = 5");
    return l_database;
}

void tst_ServerDatabase::oldBansGetTheNewIpids()
{
    QTemporaryDir l_dir;
    const Database l_database = oldDatabase(l_dir.filePath("akashi.db"));
    const auto l_ban = [&](const QString &f_ipid, const QString &f_hwid, const QString &f_address) {
        QVERIFY(l_database.change("INSERT INTO bans(IPID, HDID, IP, TIME, REASON, DURATION, MODERATOR) VALUES(?, ?, ?, 1000, 'spam', -2, 'mod')", {f_ipid, f_hwid, f_address}));
    };
    l_ban("a4885e0c", "one", "203.0.113.7");
    l_ban("eccfecc6", "two", "::ffff:203.0.113.7"); // the same person through another door
    l_ban("a4885e0c", "", "");                      // banned after they left
    l_ban("11111111", "", "");                      // nobody knows the address
    l_ban("22222222", "three", "");
    QVERIFY(l_database.change("INSERT INTO sanctions(IPID, SANCTION, EXPIRES, HWID) VALUES('a4885e0c', 'muted', -1, 'one')"));

    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("stop nobody any more: 4 "));
    const ServerDatabase l_server(l_database);
    QVERIFY(l_server.isReady());
    const QString l_ipid = l_server.fullIpidOf(QHostAddress("203.0.113.7"));
    // Also the one that was given after they left, by the end of the IPID.
    QCOMPARE(l_server.bans.byIpid(l_ipid).size(), 3);
    const QString l_short = shortIpid(l_ipid);
    QCOMPARE(l_server.bans.byIpid(l_short).size(), 3);
    QCOMPARE(l_server.bans.byIpid(l_short).first().ipid, l_short);
    QVERIFY(l_server.bans.byIpid("a4885e0c").isEmpty());
    // However they come now, they are the same person.
    for (const QString &l_address : {"::ffff:203.0.113.7", "2002:cb00:7107::5", "64:ff9b::203.0.113.7"}) {
        QVERIFY(l_server.bans.activeByIpid(l_server.fullIpidOf(QHostAddress(l_address))));
    }
    QVERIFY(!l_server.bans.activeByIpid(l_server.fullIpidOf(QHostAddress("203.0.113.8"))));
    QCOMPARE(l_server.bans.byIpid("11111111").size(), 1);
    QVERIFY(l_server.bans.activeByHwid("three"));
    // Punishments follow the computer.
    QCOMPARE(l_server.sanctions.activeFor(l_ipid, "new", 2000).size(), 0);
    QCOMPARE(l_server.sanctions.activeFor("ffffffffffffffffffffffffffffffff", "one", 2000).size(), 1);
    QCOMPARE(l_server.sanctions.activeFor("ffffffffffffffffffffffffffffffff", "new", 2000).size(), 0);

    // The copy is as it was before.
    const Database l_copy = Database::open(l_dir.filePath("backups/before-version-6-akashi.db"), Database::Access::ReadOnly);
    QVERIFY(l_copy.isOpen());
    QCOMPARE(l_copy.version(), 5);
    QCOMPARE(l_copy.read("SELECT COUNT(*) FROM bans WHERE IPID = 'a4885e0c'")->first().value(0).toInt(), 2);
}

void tst_ServerDatabase::aNewerDatabaseIsLeftAlone()
{
    const Database l_database = Database::open(":memory:");
    QVERIFY(l_database.change("PRAGMA user_version = 99"));
    QTest::ignoreMessage(QtCriticalMsg, QRegularExpression("used by a newer one"));
    const ServerDatabase l_server(l_database);
    QVERIFY(!l_server.isReady());
    QVERIFY(l_database.tables().isEmpty());
}

void tst_ServerDatabase::ipidsAreTheSameOnEveryRoute()
{
    QTemporaryDir l_dir;
    const auto l_open = [&](const QString &f_file) { return Database::open(l_dir.filePath(f_file)); };
    const QHostAddress l_address("203.0.113.7");
    QString l_ipid;
    {
        const ServerDatabase l_server(l_open("one.db"));
        QVERIFY(l_server.isReady());
        l_ipid = l_server.fullIpidOf(l_address);
        QCOMPARE(l_ipid.size(), 32);
        for (const char *l_same : {"::ffff:203.0.113.7", "2002:cb00:7107::5", "64:ff9b::203.0.113.7", "2001:0:4136:e378:8000:63bf:34ff:8ef8"}) {
            QCOMPARE(l_server.fullIpidOf(QHostAddress(QString(l_same))), l_ipid);
        }
        BanInfo l_ban{.ipid = shortIpid(l_ipid), .ip = l_address, .hdid = "", .time = 1000, .reason = "", .duration = -2, .id = 0, .moderator = "", .full_ipid = l_ipid};
        QVERIFY(l_server.bans.add(l_ban));
    }
    // Not the plain hash that anybody can make, the same after a restart, and
    // another one on another server.
    QVERIFY(!l_ipid.endsWith("a4885e0c"));
    QCOMPARE(ServerDatabase(l_open("one.db")).fullIpidOf(l_address), l_ipid);
    QVERIFY(ServerDatabase(l_open("two.db")).fullIpidOf(l_address) != l_ipid);

    // With a new key the bans still hold.
    const Database l_database = l_open("one.db");
    QVERIFY(l_database.change("DELETE FROM ipid_key"));
    const ServerDatabase l_server(l_database);
    QVERIFY(l_server.fullIpidOf(l_address) != l_ipid);
    QVERIFY(l_server.bans.activeByIpid(l_server.fullIpidOf(l_address)));
}

void tst_ServerDatabase::theWholeIpidDecides()
{
    const Database l_database = Database::open(":memory:");
    const ServerDatabase l_server(l_database);
    const QString l_banned = "68fecd3b63b272e813f600f1a4885e0c";
    const QString l_stranger = "000000000000000000000000a4885e0c";
    BanInfo l_ban{.ipid = "a4885e0c", .ip = {}, .hdid = "", .time = 1000, .reason = "", .duration = -2, .id = 0, .moderator = "", .full_ipid = l_banned};
    const int l_id = *l_server.bans.add(l_ban);
    QVERIFY(l_server.bans.activeByIpid(l_banned));
    QVERIFY(!l_server.bans.activeByIpid(l_stranger));
    QCOMPARE(l_server.bans.byIpid("a4885e0c").size(), 1);
    QVERIFY(l_server.bans.end(l_id));

    // Only the end was typed, for somebody who is not here.
    l_ban.full_ipid.clear();
    QVERIFY(l_server.bans.add(l_ban));
    QVERIFY(l_server.bans.activeByIpid(l_banned));

    // A mute that was stored with the end is replaced, not doubled.
    l_server.sanctions.set({"a4885e0c", "muted", "mod", 1000, -1, "", "", ""});
    l_server.sanctions.set({"a4885e0c", "muted", "mod", 1000, 5000, "", "", l_banned});
    QCOMPARE(l_server.sanctions.all().size(), 1);
    QCOMPARE(l_server.sanctions.activeFor(l_banned, {}, 2000).size(), 1);
    QCOMPARE(l_server.sanctions.activeFor(l_stranger, {}, 2000).size(), 0);
    l_server.sanctions.remove("a4885e0c", "muted");
    QVERIFY(l_server.sanctions.all().isEmpty());
}

void tst_ServerDatabase::aBanEndsWithAllItsEntries()
{
    const Database l_database = Database::open(":memory:");
    const ServerDatabase l_server(l_database);
    const auto l_ban = [&](const QString &f_ipid, const QString &f_hwid, qint64 f_time) {
        return *l_server.bans.add({.ipid = f_ipid, .ip = {}, .hdid = f_hwid, .time = f_time, .reason = "spam", .duration = -2, .id = 0, .moderator = "modbot"});
    };
    const int l_first = l_ban("aaa", "one", 1000);
    const int l_second = l_ban("aaa", "two", 1000);
    const int l_third = l_ban("bbb", "two", 1000);
    l_ban("ccc", "four", 1000); // somebody else at the same moment
    l_ban("aaa", "one", 2000);  // another ban
    QCOMPARE(l_server.bans.entriesOf(l_third), QList<int>({l_first, l_second, l_third}));
    QVERIFY(l_server.bans.end(l_first));
    QVERIFY(!l_server.bans.activeByIpid("bbb"));
    QVERIFY(l_server.bans.activeByIpid("ccc"));
    QVERIFY(l_server.bans.activeByIpid("aaa"));
    QVERIFY(!l_server.bans.end(999));
}

}
}

QTEST_GUILESS_MAIN(tests::unittests::tst_ServerDatabase)

#include "tst_server_database.moc"
