// AI-generated: written by Claude.
#include "core/database_service.h"

#include <QDir>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

namespace tests {
namespace unittests {

using namespace akashi;

class tst_DatabaseService : public QObject
{
    Q_OBJECT

  private Q_SLOTS:
    void upkeepCoversEveryDatabase();
    void readersReachOnlyDatabases();
};

void tst_DatabaseService::upkeepCoversEveryDatabase()
{
    QTemporaryDir l_dir;
    DatabaseService l_service(l_dir.path());
    QVERIFY(l_service.open());
    QVERIFY(l_service.database().change("CREATE TABLE things (NAME TEXT)"));
    QVERIFY(l_service.database().setVersion(3));
    // The plugin does not run any more.
    QVERIFY(l_service.openPluginDatabase("test.plugin").change("CREATE TABLE notes (TEXT TEXT)"));

    QCOMPARE(l_service.runBackups(2).result(), 2);
    const QDir l_backups(l_service.backupFolder());
    QCOMPARE(l_backups.entryList({"akashi-*.db"}).size(), 1);
    QCOMPARE(l_backups.entryList({"test.plugin-*.db"}).size(), 1);

    QSignalSpy l_triggered(&l_service, &DatabaseService::maintenanceTriggered);
    l_service.runMaintenance(true).waitForFinished();
    QCOMPARE(l_triggered.size(), 1);
    QVERIFY(l_service.database().change("INSERT INTO things VALUES('after')"));

    const QStringList l_overview = l_service.overview();
    QCOMPARE(l_overview.size(), 2);
    QVERIFY(l_overview.first().contains("akashi.db"));
    QVERIFY(l_overview.first().endsWith("schema v3"));
}

void tst_DatabaseService::readersReachOnlyDatabases()
{
    QTemporaryDir l_dir;
    DatabaseService l_service(l_dir.filePath("data"));
    QVERIFY(l_service.open());
    QVERIFY(l_service.database().change("CREATE TABLE things (NAME TEXT)"));
    QCOMPARE(l_service.openReader("main").tables(), QStringList("things"));
    QCOMPARE(l_service.openReader("").tables(), QStringList("things"));
    // A plugin that never made a database has none, and a path is no name.
    QVERIFY(!l_service.openReader("no.such.plugin").isOpen());
    QVERIFY(Database::open(l_dir.filePath("outside.db")).change("CREATE TABLE things (NAME TEXT)"));
    QVERIFY(!l_service.openReader("../../outside").isOpen());
    QVERIFY(!l_service.openPluginDatabase("../../outside").isOpen());
}

}
}

QTEST_GUILESS_MAIN(tests::unittests::tst_DatabaseService)

#include "tst_databaseservice.moc"
