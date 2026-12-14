// AI-generated: written by Claude.
#include "core/server_settings.h"
#include "settings/config_store.h"
#include "shared/files.h"
#include "world/config_loading.h"

#include <QFile>
#include <QRegularExpression>
#include <QSettings>
#include <QString>
#include <QTemporaryDir>
#include <QTest>

namespace tests {
namespace unittests {

class tst_ConfigLoading : public QObject
{
    Q_OBJECT

    typedef QMap<QString, std::pair<QString, int>> MusicList;

  private Q_SLOTS:
    void initTestCase();
    void bindIP();
    void charlist();
    void backgrounds();
    void musiclist();
    void ordered_songs();
    void regression_pr_314();
    void iprangeBans();
    void areaRules();
    void areaRulesSkipNameless();
    void malformedAreaRulesFilesLoadNothing();
    void areaSectionsAreSortedByNumber();
    void malformedMusicListLoadsNothing();
    void malformedBanFilesWarnAndLoadNothing();

  private:
    akashi::ConfigStore *m_store = nullptr;
};

void tst_ConfigLoading::initTestCase()
{
    m_store = new akashi::ConfigStore("config", this);
    ServerSettings settings(m_store);
    QVERIFY(settings.declare());
}

void tst_ConfigLoading::bindIP()
{
    ServerSettings settings(m_store);
    settings.declare();
    QCOMPARE(settings.bind_ip(), "all");
}

void tst_ConfigLoading::charlist()
{
    QStringList l_characters = akashi::readLines(m_store->filePath("characters.txt"));
    QCOMPARE(l_characters.at(0), "Zak");
    QCOMPARE(l_characters.at(1), "Adrian");
    QCOMPARE(l_characters.at(2), "Armstrong");
    QCOMPARE(l_characters.at(3), "Butz");
    QCOMPARE(l_characters.at(4), "Diego");
}

void tst_ConfigLoading::backgrounds()
{
    QStringList l_backgrounds = akashi::readLines(m_store->filePath("backgrounds.txt"));

    QCOMPARE(l_backgrounds.at(0), "Anime");
    QCOMPARE(l_backgrounds.at(1), "Zetta");
    QCOMPARE(l_backgrounds.at(2), "default");
    QCOMPARE(l_backgrounds.at(3), "birthday");
    QCOMPARE(l_backgrounds.at(4), "Christmas");
}

void tst_ConfigLoading::musiclist()
{
    akashi::config::MusicCatalog l_catalog = akashi::config::loadMusicList(m_store->filePath("music.json"));
    std::pair<QString, int> l_contents;

    l_contents = l_catalog.songs.value("==Samplelist==");
    QCOMPARE(l_contents.first, "==Samplelist==");
    QCOMPARE(l_contents.second, 0);

    l_contents = l_catalog.songs.value("Announce The Truth (JFA).opus");
    QCOMPARE(l_contents.first, "https://localhost/Announce The Truth (JFA).opus");
    QCOMPARE(l_contents.second, 98);
}

void tst_ConfigLoading::ordered_songs()
{
    akashi::config::MusicCatalog l_catalog = akashi::config::loadMusicList(m_store->filePath("music.json"));
    QCOMPARE(l_catalog.ordered.at(0), "==Samplelist==");
    QCOMPARE(l_catalog.ordered.at(1), "Announce The Truth (AA).opus");
    QCOMPARE(l_catalog.ordered.at(2), "Announce The Truth (AJ).opus");
    QCOMPARE(l_catalog.ordered.at(3), "Announce The Truth (JFA).opus");
}

void tst_ConfigLoading::regression_pr_314()
{
    const QString l_path = m_store->filePath("music.json");
    akashi::config::MusicCatalog l_first = akashi::config::loadMusicList(l_path);
    QCOMPARE(l_first.ordered.isEmpty(), false);
    QCOMPARE(l_first.ordered.size(), 4);

    akashi::config::MusicCatalog l_second = akashi::config::loadMusicList(l_path);
    QCOMPARE(l_first.ordered.size(), l_second.ordered.size());
    QCOMPARE(l_first.ordered, l_second.ordered);
}

void tst_ConfigLoading::iprangeBans()
{
    QStringList l_ipranges = akashi::config::loadIpRangeBans(m_store->filePath("ipbans.json"));
    QCOMPARE(l_ipranges.at(0), "192.0.2.0/24");
    QCOMPARE(l_ipranges.at(1), "198.51.100.0/24");
}

static QString writeAreasFile(QTemporaryDir &f_dir, const QByteArray &f_json)
{
    const QString l_path = f_dir.filePath("areas.json");
    // Fails the test here instead of returning a silent empty path.
    QFile l_file(l_path);
    if (!QTest::qVerify(l_file.open(QIODevice::WriteOnly | QIODevice::Text), "l_file.open(QIODevice::WriteOnly | QIODevice::Text)", qPrintable(l_path), __FILE__, __LINE__)) {
        return {};
    }
    l_file.write(f_json);
    l_file.close();
    return l_path;
}

void tst_ConfigLoading::areaRules()
{
    QTemporaryDir l_dir;
    const QString l_path = writeAreasFile(l_dir, R"({
        "floors": {
            "Courtroom": {
                "rules": {
                    "say_ic": [{"rule": "block", "message": "Silence in the court."}, {"rule": "apply_filter", "filter": "medieval"}],
                    "entered_area": [{"rule": "send_message", "message": "All rise."}]
                }
            }
        },
        "0:Basement": {
            "background": "gs4",
            "rules": {
                "add_evidence": [{"rule": "check_setting", "setting": "evidence_allowed"}]
            }
        },
        "1:Hallway": {
            "background": "gs4"
        }
    })");

    const akashi::config::AreaRulesConfig l_config = akashi::config::loadAreaRules(l_path);
    QCOMPARE(l_config.floor_rules.size(), 1);
    QStringList l_found;
    for (const akashi::AreaRule &l_rule : l_config.floor_rules.value("Courtroom")) {
        l_found << l_rule.action + " " + l_rule.rule + " " + l_rule.owner_id;
    }
    QCOMPARE(l_found, QStringList({"entered_area send_message config", "say_ic block config", "say_ic apply_filter config"}));

    // Only areas that declare rules appear; the key is the area index.
    QCOMPARE(l_config.area_rules.size(), 1);
    const auto l_area_rules = l_config.area_rules.constBegin().value();
    QCOMPARE(l_area_rules.size(), 1);
    QCOMPARE(l_area_rules[0].action, QString("add_evidence"));
    QCOMPARE(l_area_rules[0].rule, QString("check_setting"));
    QCOMPARE(l_area_rules[0].settings, QVariantMap({{"setting", "evidence_allowed"}}));
}

void tst_ConfigLoading::areaRulesSkipNameless()
{
    QTemporaryDir l_dir;
    const QString l_path = writeAreasFile(l_dir, R"({
        "floors": {
            "Lobby": {
                "rules": {
                    "play_music": [{"message": "no name here"}, {"rule": "block"}],
                    "say_ic": {"rule": "block"}
                }
            }
        }
    })");

    // The skip announces itself so a typo does not vanish silently.
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("has no name and was skipped"));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("\"say_ic\" are not a list and were skipped"));
    const akashi::config::AreaRulesConfig l_config = akashi::config::loadAreaRules(l_path);
    const auto l_rules = l_config.floor_rules.value("Lobby");
    QCOMPARE(l_rules.size(), 1);
    QCOMPARE(l_rules[0].rule, QString("block"));
}

void tst_ConfigLoading::malformedAreaRulesFilesLoadNothing()
{
    // Broken JSON: the loader warns and answers with an empty config.
    QTemporaryDir l_dir;
    const QString l_broken = writeAreasFile(l_dir, "{ this is not json");
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Unable to load area rules"));
    const akashi::config::AreaRulesConfig l_config = akashi::config::loadAreaRules(l_broken);
    QVERIFY(l_config.floor_rules.isEmpty());
    QVERIFY(l_config.area_rules.isEmpty());

    // Valid JSON that is not an object is refused the same way.
    QTemporaryDir l_array_dir;
    const QString l_array = writeAreasFile(l_array_dir, R"(["not", "an", "object"])");
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Unable to load area rules"));
    const akashi::config::AreaRulesConfig l_array_config = akashi::config::loadAreaRules(l_array);
    QVERIFY(l_array_config.floor_rules.isEmpty());
    QVERIFY(l_array_config.area_rules.isEmpty());

    // A file that does not exist loads nothing and stays quiet.
    const akashi::config::AreaRulesConfig l_missing = akashi::config::loadAreaRules(l_dir.filePath("missing.json"));
    QVERIFY(l_missing.floor_rules.isEmpty());
    QVERIFY(l_missing.area_rules.isEmpty());
}

void tst_ConfigLoading::areaSectionsAreSortedByNumber()
{
    QTemporaryDir l_dir;
    const QString l_path = l_dir.filePath("areas.ini");
    QSettings l_settings(l_path, QSettings::IniFormat);
    for (const QString &l_key : {"10:Attic", "2:Court: Hall", "floors", "2:Annex"}) {
        l_settings.setValue(l_key + "/floor", "Default");
    }
    // Two areas with the same number keep the order of the file.
    QCOMPARE(akashi::config::areaSections(l_settings), QStringList({"2:Annex", "2:Court: Hall", "10:Attic"}));
    QCOMPARE(akashi::config::parseAreaSection("2:Court: Hall")->name, QStringLiteral("Court: Hall"));
    QVERIFY(!akashi::config::parseAreaSection("floors"));
}

void tst_ConfigLoading::malformedMusicListLoadsNothing()
{
    QTemporaryDir l_dir;
    const QString l_broken = writeAreasFile(l_dir, "{ this is not json");
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Unable to load music list"));
    const akashi::config::MusicCatalog l_catalog = akashi::config::loadMusicList(l_broken);
    QVERIFY(l_catalog.songs.isEmpty());
    QVERIFY(l_catalog.ordered.isEmpty());

    // A missing file warns that it cannot open and loads nothing.
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Unable to load music list"));
    const akashi::config::MusicCatalog l_missing = akashi::config::loadMusicList(l_dir.filePath("missing.json"));
    QVERIFY(l_missing.songs.isEmpty());
    QVERIFY(l_missing.ordered.isEmpty());
}

void tst_ConfigLoading::malformedBanFilesWarnAndLoadNothing()
{
    // A broken ipbans.json must warn instead of silently unbanning everyone.
    QTemporaryDir l_dir;
    const QString l_broken = writeAreasFile(l_dir, "{ this is not json");
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Unable to load IP range bans"));
    QVERIFY(akashi::config::loadIpRangeBans(l_broken).isEmpty());

    // Valid JSON that is not an object is refused the same way.
    QTemporaryDir l_array_dir;
    const QString l_array = writeAreasFile(l_array_dir, R"(["not", "an", "object"])");
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Unable to load IP range bans"));
    QVERIFY(akashi::config::loadIpRangeBans(l_array).isEmpty());

    // The same for the ASN ban list, which also skips non-numeric entries.
    QTemporaryDir l_asn_dir;
    const QString l_asn_broken = writeAreasFile(l_asn_dir, "{ this is not json");
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Unable to load banned ASNs"));
    QVERIFY(akashi::config::loadBannedAsns(l_asn_broken).isEmpty());

    QTemporaryDir l_mixed_dir;
    const QString l_mixed = writeAreasFile(l_mixed_dir, R"({"asn": ["64512", "not-a-number"]})");
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("not a number"));
    QCOMPARE(akashi::config::loadBannedAsns(l_mixed), QList<quint32>({64512}));
}

}
}

QTEST_APPLESS_MAIN(tests::unittests::tst_ConfigLoading)

#include "tst_config_loading.moc"
