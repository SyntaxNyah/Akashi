// AI-generated: written by Claude.
#include "akashi/database.h"
#include "database/database_upkeep.h"

#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>

#include <memory>

using namespace akashi;

class tst_Database : public QObject
{
    Q_OBJECT

  private Q_SLOTS:
    void readsWhatWasStored();
    void aFailureIsNotAnEmptyAnswer();
    void nothingWorksWhenItIsNotOpen();
    void rolledBackChangesAreGone();
    void readOnlyRefusesChanges();
    void staysOnItsThread();
    void updatesRunOnce();
    void aFailedStepIsUndone();
    void copiesBeforeAnUpdate();
    void backupsKeepTheNewest();
    void worksWhileItIsTidied();
};

static int count(const Database &f_database, const QString &f_table)
{
    const auto l_rows = f_database.read("SELECT COUNT(*) FROM " + f_table);
    return l_rows ? l_rows->first().value(0).toInt() : -1;
}

void tst_Database::readsWhatWasStored()
{
    const Database l_database = Database::open(":memory:");
    QVERIFY(l_database.isOpen());
    QVERIFY(l_database.change("CREATE TABLE things (ID INTEGER PRIMARY KEY, NAME TEXT, SIZE INTEGER)"));
    QCOMPARE(l_database.change("INSERT INTO things(NAME, SIZE) VALUES(?, ?)", {"lamp", 3})->new_id, 1);
    QCOMPARE(l_database.change("INSERT INTO things(NAME, SIZE) VALUES(?, ?)", {"it's; DROP TABLE things", 5})->new_id, 2);
    QCOMPARE(l_database.change("UPDATE things SET SIZE = 9")->rows, 2);

    const auto l_rows = l_database.read("SELECT NAME, SIZE FROM things ORDER BY ID");
    QVERIFY(l_rows);
    QCOMPARE(l_rows->size(), 2);
    QCOMPARE(l_rows->at(1).value(0).toString(), QStringLiteral("it's; DROP TABLE things"));
    QCOMPARE(l_rows->at(1).value("size").toInt(), 9);
    QVERIFY(!l_rows->at(1).value("COLOUR").isValid());
    QCOMPARE(l_rows->at(0).names(), QStringList({"NAME", "SIZE"}));
    QCOMPARE(l_database.tables(), QStringList("things"));
    QCOMPARE(l_database.columns("things"), QStringList({"ID", "NAME", "SIZE"}));
}

void tst_Database::aFailureIsNotAnEmptyAnswer()
{
    const Database l_database = Database::open(":memory:");
    QVERIFY(l_database.change("CREATE TABLE things (NAME TEXT)"));
    const auto l_rows = l_database.read("SELECT * FROM things WHERE NAME = ?", {"lamp"});
    QVERIFY(l_rows);
    QVERIFY(l_rows->isEmpty());
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("SELECT \\* FROM nowhere failed: .*nowhere"));
    QVERIFY(!l_database.read("SELECT * FROM nowhere"));
    QVERIFY(l_database.lastError().contains("nowhere"));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("INSERT .* failed"));
    QVERIFY(!l_database.change("INSERT INTO things VALUES(?, ?)", {1, 2}));
}

void tst_Database::nothingWorksWhenItIsNotOpen()
{
    const Database l_database;
    QVERIFY(!l_database.isOpen());
    QVERIFY(!l_database.read("SELECT 1"));
    QVERIFY(!l_database.change("CREATE TABLE things (NAME TEXT)"));
    QVERIFY(!l_database.begin());
    QVERIFY(!l_database.update({{1, [](const Database &) { return true; }}}));
    QVERIFY(!l_database.opener()().isOpen());
    QVERIFY(!l_database.lastError().isEmpty());
}

void tst_Database::rolledBackChangesAreGone()
{
    const Database l_database = Database::open(":memory:");
    QVERIFY(l_database.change("CREATE TABLE things (NAME TEXT)"));
    QVERIFY(l_database.begin());
    QVERIFY(l_database.change("INSERT INTO things VALUES('lamp')"));
    QVERIFY(l_database.rollback());
    QCOMPARE(count(l_database, "things"), 0);
    QVERIFY(l_database.begin());
    QVERIFY(l_database.change("INSERT INTO things VALUES('lamp')"));
    QVERIFY(l_database.commit());
    QCOMPARE(count(l_database, "things"), 1);
}

void tst_Database::readOnlyRefusesChanges()
{
    QTemporaryDir l_dir;
    const QString l_file = l_dir.filePath("folder/vault.db");
    // Reading never makes a file.
    QVERIFY(!Database::open(l_file, Database::Access::ReadOnly).isOpen());
    QVERIFY(!QFile::exists(l_file));

    const Database l_database = Database::open(l_file);
    QVERIFY(l_database.change("CREATE TABLE vault (GOLD TEXT)"));
    QVERIFY(l_database.change("INSERT INTO vault VALUES('safe')"));
    const Database l_reader = Database::open(l_file, Database::Access::ReadOnly);
    QCOMPARE(l_reader.read("SELECT GOLD FROM vault")->first().value(0).toString(), QStringLiteral("safe"));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("INSERT .* failed"));
    QVERIFY(!l_reader.change("INSERT INTO vault VALUES('stolen')"));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("DROP .* failed"));
    QVERIFY(!l_reader.change("DROP TABLE vault"));
    QCOMPARE(count(l_database, "vault"), 1);
}

void tst_Database::staysOnItsThread()
{
    QTemporaryDir l_dir;
    const Database l_database = Database::open(l_dir.filePath("shared.db"));
    QVERIFY(l_database.change("CREATE TABLE things (NAME TEXT)"));
    bool l_worked_with_ours = true;
    bool l_worked_with_its_own = false;
    QTest::ignoreMessage(QtCriticalMsg, QRegularExpression("opened on another thread"));
    const std::unique_ptr<QThread> l_thread(QThread::create([&, l_opener = l_database.opener()] {
        l_worked_with_ours = l_database.change("INSERT INTO things VALUES('ours')").has_value();
        l_worked_with_its_own = l_opener().change("INSERT INTO things VALUES('its own')").has_value();
    }));
    l_thread->start();
    QVERIFY(l_thread->wait(10000));
    QVERIFY(!l_worked_with_ours);
    QVERIFY(l_worked_with_its_own);
    QCOMPARE(count(l_database, "things"), 1);
}

void tst_Database::updatesRunOnce()
{
    QTemporaryDir l_dir;
    QStringList l_ran;
    const auto l_step = [&l_ran](int f_version, const QString &f_sql) {
        return DatabaseStep{f_version, [&l_ran, f_sql](const Database &f_database) {
                                l_ran.append(f_sql);
                                return f_database.change(f_sql).has_value();
                            }};
    };
    const QList<DatabaseStep> l_steps{l_step(1, "CREATE TABLE things (NAME TEXT)"), l_step(2, "ALTER TABLE things ADD COLUMN SIZE INTEGER")};
    const Database l_database = Database::open(l_dir.filePath("steps.db"));
    QVERIFY(l_database.update(l_steps));
    QVERIFY(l_database.update(l_steps));
    QCOMPARE(l_ran.size(), 2);
    QCOMPARE(l_database.version(), 2);
    // There was nothing to lose in a new one.
    QVERIFY(!QDir(l_dir.filePath("backups")).exists());
}

void tst_Database::aFailedStepIsUndone()
{
    const Database l_database = Database::open(":memory:");
    bool l_went_on = false;
    const QList<DatabaseStep> l_steps{
        {1, [](const Database &f_database) { return f_database.change("CREATE TABLE ledger (ENTRY TEXT)").has_value(); }},
        {2, [](const Database &f_database) { return f_database.change("INSERT INTO ledger VALUES('phantom')") && false; }},
        {3, [&l_went_on](const Database &) { return l_went_on = true; }}};
    QTest::ignoreMessage(QtCriticalMsg, QRegularExpression("could not be updated to version 2"));
    QVERIFY(!l_database.update(l_steps));
    QCOMPARE(l_database.version(), 1);
    QCOMPARE(count(l_database, "ledger"), 0);
    QVERIFY(!l_went_on);
}

void tst_Database::copiesBeforeAnUpdate()
{
    QTemporaryDir l_dir;
    const auto l_add_column = [](const QString &f_name) {
        return [f_name](const Database &f_database) { return f_database.change("ALTER TABLE things ADD COLUMN " + f_name + " TEXT").has_value(); };
    };
    {
        const Database l_database = Database::open(l_dir.filePath("old.db"));
        QVERIFY(l_database.change("CREATE TABLE things (NAME TEXT)"));
        QVERIFY(l_database.setVersion(1));
    }
    const Database l_database = Database::open(l_dir.filePath("old.db"));
    QVERIFY(l_database.update({{2, l_add_column("A")}}, l_dir.filePath("copies")));
    QVERIFY(l_database.update({{3, l_add_column("B")}}, l_dir.filePath("copies")));
    // One copy is enough for updates that follow each other.
    QCOMPARE(QDir(l_dir.filePath("copies")).entryList(QDir::Files), QStringList("before-version-2-old.db"));
    const Database l_copy = Database::open(l_dir.filePath("copies/before-version-2-old.db"), Database::Access::ReadOnly);
    QCOMPARE(l_copy.version(), 1);
    QCOMPARE(l_copy.columns("things"), QStringList("NAME"));
}

void tst_Database::backupsKeepTheNewest()
{
    QTemporaryDir l_dir;
    const Database l_database = Database::open(l_dir.filePath("it's.db"));
    QVERIFY(l_database.change("CREATE TABLE souvenirs (NOTE TEXT)"));
    QVERIFY(l_database.change("INSERT INTO souvenirs VALUES('backed up')"));
    QVERIFY(QDir(l_dir.path()).mkpath("backups"));
    const QDir l_backups(l_dir.filePath("backups"));
    for (const QString &l_name : {QStringLiteral("it's-20200101-000000.db"), QStringLiteral("it's-20200102-000000.db"), QStringLiteral("it's-other-20200101-000000.db")}) {
        QFile l_file(l_backups.filePath(l_name));
        QVERIFY(l_file.open(QIODevice::WriteOnly));
    }

    DatabaseUpkeep l_upkeep;
    QCOMPARE(l_upkeep.backUp({l_dir.filePath("it's.db"), l_dir.filePath("missing.db")}, l_backups.path(), 2).result(), 1);
    QVERIFY(!QFile::exists(l_dir.filePath("missing.db")));
    // The copies of the other database are not its own.
    QVERIFY(l_backups.exists("it's-other-20200101-000000.db"));
    QVERIFY(!l_backups.exists("it's-20200101-000000.db"));
    const QStringList l_copies = l_backups.entryList({"it's-2*"}, QDir::Files, QDir::Name);
    QCOMPARE(l_copies.size(), 2);
    const Database l_copy = Database::open(l_backups.filePath(l_copies.last()), Database::Access::ReadOnly);
    QCOMPARE(l_copy.read("SELECT NOTE FROM souvenirs")->first().value(0).toString(), QStringLiteral("backed up"));
}

void tst_Database::worksWhileItIsTidied()
{
    QTemporaryDir l_dir;
    const Database l_database = Database::open(l_dir.filePath("busy.db"));
    QVERIFY(l_database.change("CREATE TABLE things (NAME TEXT)"));
    QVERIFY(l_database.begin());
    for (int i = 0; i < 20000; ++i) {
        QVERIFY(l_database.change("INSERT INTO things VALUES(?)", {QString(100, 'x')}));
    }
    QVERIFY(l_database.commit());

    DatabaseUpkeep l_upkeep;
    const QFuture<void> l_tidied = l_upkeep.tidy({l_dir.filePath("busy.db")}, true);
    int l_expected = 20000;
    while (!l_tidied.isFinished()) {
        QCOMPARE(count(l_database, "things"), l_expected);
        QVERIFY(l_database.change("INSERT INTO things VALUES('meanwhile')"));
        ++l_expected;
    }
    QVERIFY(l_database.change("INSERT INTO things VALUES('after')"));
    QCOMPARE(count(l_database, "things"), l_expected + 1);
}

QTEST_GUILESS_MAIN(tst_Database)

#include "tst_database.moc"
