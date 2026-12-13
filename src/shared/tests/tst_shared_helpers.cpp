// AI-generated: written by Claude.
#include "shared/address.h"
#include "shared/convert.h"
#include "shared/files.h"
#include "shared/owned_registry.h"
#include "shared/random.h"
#include "shared/text.h"

#include <QHash>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTest>

#include <limits>

namespace tests {
namespace unittests {

class tst_SharedHelpers : public QObject
{
    Q_OBJECT

  private Q_SLOTS:
    void ownersOfAddresses_data();
    void ownersOfAddresses();
    void convertValue_data();
    void convertValue();
    void splitsLists();
    void parsesDurations_data();
    void parsesDurations();
    void randomStaysInRange();
    void randomEntryOfAList();
    void readsTextFiles();
    void readsJsonFiles();
    void saysWhyJsonIsUnusable();
    void pathsStayInTheirFolder();
    void spaceCheckHoldsTheMargin();
    void writeFileWritesAtomicallyAndReadsBack();
    void sanitizedFileName_data();
    void sanitizedFileName();
    void removesByOwner();
    void insertsByOrder();

  private:
    static QString write(const QTemporaryDir &f_dir, const QString &f_name, const QByteArray &f_content);
};

QString tst_SharedHelpers::write(const QTemporaryDir &f_dir, const QString &f_name, const QByteArray &f_content)
{
    QFile l_file(f_dir.filePath(f_name));
    if (l_file.open(QIODevice::WriteOnly)) {
        l_file.write(f_content);
    }
    return l_file.fileName();
}

void tst_SharedHelpers::convertValue_data()
{
    QTest::addColumn<QVariant>("value");
    QTest::addColumn<int>("type");
    QTest::addColumn<QVariant>("expected"); // invalid when it must not fit

    QTest::newRow("true") << QVariant("True") << int(QMetaType::Bool) << QVariant(true);
    QTest::newRow("1 as bool") << QVariant(1) << int(QMetaType::Bool) << QVariant(true);
    QTest::newRow("0 as bool") << QVariant("0") << int(QMetaType::Bool) << QVariant(false);
    QTest::newRow("word as bool") << QVariant("maybe") << int(QMetaType::Bool) << QVariant();
    QTest::newRow("number") << QVariant("27016") << int(QMetaType::Int) << QVariant(27016);
    QTest::newRow("word as number") << QVariant("many") << int(QMetaType::Int) << QVariant();
    QTest::newRow("double") << QVariant("0.5") << int(QMetaType::Double) << QVariant(0.5);
    QTest::newRow("list") << QVariant(QStringList{"a", "b"}) << int(QMetaType::QStringList) << QVariant(QStringList{"a", "b"});
    QTest::newRow("text") << QVariant(5) << int(QMetaType::QString) << QVariant("5");
}

void tst_SharedHelpers::convertValue()
{
    QFETCH(QVariant, value);
    QFETCH(int, type);
    QFETCH(QVariant, expected);

    const std::optional<QVariant> l_result = akashi::convertValue(value, type);
    QCOMPARE(l_result.has_value(), expected.isValid());
    if (l_result) {
        QCOMPARE(*l_result, expected);
        QCOMPARE(l_result->typeId(), type);
    }
}

void tst_SharedHelpers::splitsLists()
{
    QCOMPARE(akashi::splitList(" one, two ,,three, "), QStringList({"one", "two", "three"}));
    QCOMPARE(akashi::splitList("a;b", QLatin1Char(';')), QStringList({"a", "b"}));
    QVERIFY(akashi::splitList("").isEmpty());
}

void tst_SharedHelpers::parsesDurations_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<qint64>("seconds"); // -1 when it must be refused

    QTest::newRow("compound") << "1h30m" << qint64(5400);
    QTest::newRow("upper case") << "30M1H" << qint64(5400);
    QTest::newRow("week and day") << "1w1d" << qint64(8 * 86400);
    QTest::newRow("year") << "1y" << qint64(365 * 86400);
    QTest::newRow("zero") << "0s" << qint64(0);
    QTest::newRow("beyond an int") << "100y" << qint64(100ll * 365 * 86400);
    QTest::newRow("too long") << "99999999999999y" << qint64(-1);
    QTest::newRow("too many digits") << "99999999999999999999999s" << qint64(-1);
    QTest::newRow("no unit") << "90" << qint64(-1);
    QTest::newRow("negative") << "-1h" << qint64(-1);
    QTest::newRow("text behind") << "1hour" << qint64(-1);
    QTest::newRow("empty") << "" << qint64(-1);
}

void tst_SharedHelpers::parsesDurations()
{
    QFETCH(QString, text);
    QFETCH(qint64, seconds);
    QCOMPARE(akashi::parseDuration(text).value_or(-1), seconds);
}

void tst_SharedHelpers::randomStaysInRange()
{
    bool l_saw_low = false;
    bool l_saw_high = false;
    for (int i = 0; i < 1000; ++i) {
        const int l_number = akashi::randomInt(1, 3);
        QVERIFY(l_number >= 1 && l_number <= 3);
        l_saw_low |= l_number == 1;
        l_saw_high |= l_number == 3;
    }
    QVERIFY(l_saw_low && l_saw_high);
    QCOMPARE(akashi::randomInt(5, 5), 5);
    QCOMPARE(akashi::randomInt(5, 1), 5);
    const int l_top = std::numeric_limits<int>::max();
    QVERIFY(akashi::randomInt(l_top - 1, l_top) >= l_top - 1);
}

void tst_SharedHelpers::randomEntryOfAList()
{
    QCOMPARE(akashi::randomEntry(QStringList{"only"}), QStringLiteral("only"));
    QCOMPARE(akashi::randomEntry(QStringList()), QString());
}

void tst_SharedHelpers::readsTextFiles()
{
    QTemporaryDir l_dir;
    const QString l_path = write(l_dir, "list.txt", "# comment\r\n one \r\n\r\ntwo\r\n");
    QCOMPARE(akashi::readLines(l_path), QStringList({"# comment", "one", "", "two"}));
    QCOMPARE(akashi::readEntries(l_path), QStringList({"one", "two"}));
    QVERIFY(akashi::readLines(l_dir.filePath("missing.txt")).isEmpty());
}

void tst_SharedHelpers::readsJsonFiles()
{
    QTest::failOnWarning(QRegularExpression(".*"));
    QTemporaryDir l_dir;
    const QString l_path = write(l_dir, "object.json", R"({"a": 1})");
    QCOMPARE(akashi::readJsonObject(l_path, "test data").value().value("a").toInt(), 1);
    QVERIFY(akashi::readJson(write(l_dir, "array.json", "[1]"), "test data")->isArray());
    // A file that does not exist is nothing to warn about unless asked.
    QVERIFY(!akashi::readJsonObject(l_dir.filePath("missing.json"), "test data"));
}

void tst_SharedHelpers::saysWhyJsonIsUnusable()
{
    QTemporaryDir l_dir;
    const QRegularExpression l_warning("Unable to load test data from .*Error: .+");
    QTest::ignoreMessage(QtWarningMsg, l_warning);
    QVERIFY(!akashi::readJsonObject(write(l_dir, "broken.json", "{"), "test data"));
    QTest::ignoreMessage(QtWarningMsg, l_warning);
    QVERIFY(!akashi::readJsonObject(write(l_dir, "array.json", "[]"), "test data"));
    QTest::ignoreMessage(QtWarningMsg, l_warning);
    QVERIFY(!akashi::readJson(l_dir.filePath("missing.json"), "test data", akashi::IfMissing::Warn));
}

void tst_SharedHelpers::pathsStayInTheirFolder()
{
    QTemporaryDir l_dir;
    const QString l_folder = l_dir.filePath("plugins/mine");
    QCOMPARE(akashi::pathInside(l_folder, "logs/events.db"), l_folder + "/logs/events.db");
    QCOMPARE(akashi::pathInside(l_folder, "a/../b.txt"), l_folder + "/b.txt");
    QVERIFY(!akashi::pathInside(l_folder, "../other/data.db"));
    // A folder that only starts with the same name is another folder.
    QVERIFY(!akashi::pathInside(l_folder, "../mine-too/data.db"));
    QVERIFY(!akashi::pathInside(l_folder, "../../../etc/passwd"));
    QVERIFY(!akashi::pathInside(l_folder, "/etc/passwd"));
}

void tst_SharedHelpers::spaceCheckHoldsTheMargin()
{
    QTemporaryDir l_tmp;
    // A small write fits; one the size of the volume itself never does.
    QVERIFY(akashi::hasSpaceFor(l_tmp.filePath("small.txt"), 1024));
    QVERIFY(!akashi::hasSpaceFor(l_tmp.filePath("giant.txt"), Q_INT64_C(9000000000000000000)));

    // A target whose folders do not exist yet still finds its volume.
    QVERIFY(akashi::hasSpaceFor(l_tmp.filePath("not/yet/made/file.txt"), 1024));
}

void tst_SharedHelpers::writeFileWritesAtomicallyAndReadsBack()
{
    QTemporaryDir l_tmp;
    const QString l_path = l_tmp.filePath("storage/notes/case.txt");
    QVERIFY(!akashi::writeFile(l_path, "first draft\n").has_value());

    QFile l_file(l_path);
    QVERIFY(l_file.open(QIODevice::ReadOnly));
    QCOMPARE(l_file.readAll(), QByteArray("first draft\n"));
    l_file.close();

    // Overwriting replaces the whole file, never appends.
    QVERIFY(!akashi::writeFile(l_path, "final\n").has_value());
    QVERIFY(l_file.open(QIODevice::ReadOnly));
    QCOMPARE(l_file.readAll(), QByteArray("final\n"));
}

void tst_SharedHelpers::sanitizedFileName_data()
{
    QTest::addColumn<QString>("input");
    QTest::addColumn<bool>("valid");
    QTest::addColumn<QString>("expected");

    QTest::addRow("Plain name") << "my_testimony-1" << true << "my_testimony-1";
    QTest::addRow("Lowercased and trimmed") << "  Case1  " << true << "case1";
    QTest::addRow("Parent traversal") << "../../etc/passwd" << false << "";
    QTest::addRow("Subdirectory") << "sub/name" << false << "";
    QTest::addRow("Backslash") << "sub\\name" << false << "";
    QTest::addRow("Dots") << "case.1" << false << "";
    QTest::addRow("Empty") << "" << false << "";
    QTest::addRow("Spaces inside") << "my case" << false << "";
}

void tst_SharedHelpers::sanitizedFileName()
{
    QFETCH(QString, input);
    QFETCH(bool, valid);
    QFETCH(QString, expected);

    const std::optional<QString> l_result = akashi::sanitizedFileName(input);
    QCOMPARE(l_result.has_value(), valid);
    if (valid) {
        QCOMPARE(*l_result, expected);
    }
}

struct Entry
{
    int order = 0;
    QString owner_id;
};

void tst_SharedHelpers::removesByOwner()
{
    QList<Entry> l_list = {{1, "a"}, {2, "b"}, {3, "a"}};
    akashi::removeOwnedBy(l_list, "a");
    QCOMPARE(l_list.size(), 1);
    QCOMPARE(l_list.first().owner_id, QStringLiteral("b"));

    QHash<QString, Entry> l_hash = {{"one", {1, "a"}}, {"two", {2, "b"}}};
    akashi::removeOwnedBy(l_hash, "a");
    QCOMPARE(l_hash.keys(), QStringList("two"));

    QHash<QString, QList<Entry>> l_lists = {{"mixed", {{1, "a"}, {2, "b"}}}, {"own", {{1, "a"}}}};
    akashi::removeOwnedFromLists(l_lists, "a");
    QCOMPARE(l_lists.keys(), QStringList("mixed"));
    QCOMPARE(l_lists.value("mixed").size(), 1);
}

void tst_SharedHelpers::insertsByOrder()
{
    QList<Entry> l_list;
    akashi::insertByOrder(l_list, {5, "first"});
    akashi::insertByOrder(l_list, {5, "second"});
    akashi::insertByOrder(l_list, {1, "front"});
    akashi::insertByOrder(l_list, {9, "back"});
    QStringList l_sequence;
    for (const Entry &l_entry : std::as_const(l_list)) {
        l_sequence.append(l_entry.owner_id);
    }
    QCOMPARE(l_sequence, QStringList({"front", "first", "second", "back"}));
}

void tst_SharedHelpers::ownersOfAddresses_data()
{
    QTest::addColumn<QString>("address");
    QTest::addColumn<QString>("owner");
    QTest::newRow("IPv4") << "203.0.113.7" << "203.0.113.7";
    QTest::newRow("IPv4 written as IPv6") << "::ffff:203.0.113.7" << "203.0.113.7";
    QTest::newRow("6to4") << "2002:cb00:7107:1234::99" << "203.0.113.7";
    // The example of RFC 4380.
    QTest::newRow("Teredo") << "2001:0:4136:e378:8000:63bf:3fff:fdd2" << "192.0.2.45";
    QTest::newRow("NAT64") << "64:ff9b::203.0.113.7" << "203.0.113.7";
    // Everybody behind such an address has the same one, so it stays IPv6.
    QTest::newRow("6to4 of a private address") << "2002:c0a8:0101:5::1" << "2002:c0a8:101:5::/64";
    QTest::newRow("6to4 of a shared address") << "2002:6440:1:5::1" << "2002:6440:1:5::/64";
    QTest::newRow("a home network") << "2001:db8:1:2:aaaa::1" << "2001:db8:1:2::/64";
    QTest::newRow("its other address") << "2001:db8:1:2:bbbb:cccc::9" << "2001:db8:1:2::/64";
    QTest::newRow("the neighbours") << "2001:db8:1:3::1" << "2001:db8:1:3::/64";
    QTest::newRow("with a scope") << "fe80::1%eth0" << "fe80::/64";
    QTest::newRow("this computer") << "::1" << "::1";
    QTest::newRow("private IPv4 written as IPv6") << "::ffff:192.168.1.5" << "192.168.1.5";
}

void tst_SharedHelpers::ownersOfAddresses()
{
    QFETCH(QString, address);
    QFETCH(QString, owner);
    const QHostAddress l_address(address);
    QVERIFY(!l_address.isNull());
    QCOMPARE(akashi::addressOwner(l_address), owner);
}

} // namespace unittests
} // namespace tests

QTEST_GUILESS_MAIN(tests::unittests::tst_SharedHelpers)

#include "tst_shared_helpers.moc"
