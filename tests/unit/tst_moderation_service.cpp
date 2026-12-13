// AI-generated: written by Claude.
#include "akashi/event.h"
#include "akashi/log_event.h"
#include "akashi/sanctions.h"
#include "core/character_list.h"
#include "core/client_session.h"
#include "core/db_manager.h"
#include "core/moderation_service.h"
#include "core/player_directory.h"
#include "core/scheduler.h"
#include "log/log.h"
#include "testtools/fake_connection.h"
#include "world/rule_registry.h"

#include <QSqlDatabase>
#include <QTest>

#include <memory>

namespace tests {
namespace unittests {

// The moderation and what it works with, without a server.
struct Rig
{
    explicit Rig(const QString &f_database)
    {
        database = QSqlDatabase::addDatabase("QSQLITE", f_database);
        database.setDatabaseName(":memory:");
        database.open();
        db = std::make_unique<DbManager>(database);
        service = std::make_unique<akashi::CoreModerationService>(*db, players, characters, scheduler, log, rules, nullptr);
        players.setCapacity(5);
        for (const QString &l_event : {QString(akashi::KickIssuedEvent::id), QString(akashi::BanIssuedEvent::id)}) {
            rules.registerObserver(l_event, 0, [this, l_event](const akashi::RuleContext &) { events.append(l_event); });
        }
    }
    ~Rig() { qDeleteAll(players.sessions()); }

    akashi::ClientSession *join(const QString &f_ip, const QString &f_hwid)
    {
        const int l_id = players.takeId();
        connections.append(new akashi::FakeConnection(true));
        connections.last()->setPeerAddress(QHostAddress(f_ip));
        auto *l_client = new akashi::ClientSession({.players = &players, .moderation = service.get()}, connections.last(), l_id);
        l_client->session_full_ipid = db->fullIpidOf(QHostAddress(f_ip));
        l_client->session_ipid = DbManager::shortIpid(l_client->fullIpid());
        players.addSession(l_client);
        l_client->setHwid(f_hwid);
        return l_client;
    }

    QSqlDatabase database;
    std::unique_ptr<DbManager> db;
    akashi::PlayerDirectory players;
    akashi::CharacterList characters{{"Phoenix", "Edgeworth", "Maya"}};
    akashi::Scheduler scheduler;
    akashi::Log log;
    akashi::RuleRegistry rules;
    std::unique_ptr<akashi::CoreModerationService> service;
    QList<akashi::FakeConnection *> connections;
    QStringList events;
};

class tst_ModerationService : public QObject
{
    Q_OBJECT

  private Q_SLOTS:
    void banHistoryReadsTheBanTable();
    void activeSanctionsSkipExpiredRows();
    void sanctionsFollowThePerson();
    void theIssuerIsLeftAlone();
    void charcursesBringTheirCharacters();
    void kicksEveryoneBehindAnAddress();
    void bansEveryMachineOnce();
    void whoLeftCanStillBeBanned();
    void peopleAreNamedInEveryWay();
};

void tst_ModerationService::banHistoryReadsTheBanTable()
{
    Rig l_rig("test_moderation_bans");

    DbManager::BanInfo l_ban;
    l_ban.ipid = "abcd1234";
    l_ban.hdid = "hw-001";
    l_ban.time = 1000;
    l_ban.duration = 60;
    l_ban.reason = "spamming";
    l_ban.moderator = "mod";
    l_rig.db->addBan(l_ban);

    const auto l_by_ipid = l_rig.service->banHistory("abcd1234");
    QCOMPARE(l_by_ipid.size(), 1);
    QCOMPARE(l_by_ipid.first().reason, QStringLiteral("spamming"));
    QCOMPARE(l_by_ipid.first().time, 1000);
    QCOMPARE(l_by_ipid.first().duration, 60);
    QCOMPARE(l_by_ipid.first().moderator, QStringLiteral("mod"));

    const auto l_by_hwid = l_rig.service->banHistoryByHwid("hw-001");
    QCOMPARE(l_by_hwid.size(), 1);
    QCOMPARE(l_by_hwid.first().ipid, QStringLiteral("abcd1234"));

    QVERIFY(l_rig.service->banHistory("nobody").isEmpty());
}

void tst_ModerationService::activeSanctionsSkipExpiredRows()
{
    Rig l_rig("test_moderation_sanctions");

    const qint64 l_now = QDateTime::currentSecsSinceEpoch();
    l_rig.db->upsertSanction({"abcd1234", "muted", "modbot", l_now - 100, l_now + 600});
    l_rig.db->upsertSanction({"abcd1234", "gimped", "mod", l_now - 600, l_now - 100});

    const auto l_active = l_rig.service->activeSanctions("abcd1234");
    QCOMPARE(l_active.size(), 1);
    QCOMPARE(l_active.first().sanction, QStringLiteral("muted"));
    QCOMPARE(l_active.first().issuer, QStringLiteral("modbot"));
}

void tst_ModerationService::sanctionsFollowThePerson()
{
    Rig l_rig("test_moderation_follow");
    akashi::ClientSession *l_first = l_rig.join("10.0.0.1", "machine");
    akashi::ClientSession *l_other = l_rig.join("10.0.0.2", "other machine");
    l_rig.service->applySanction(l_first->ipid(), l_first->hwid(), "muted", "mod", std::nullopt);
    QVERIFY(l_first->hasSanction("muted"));
    QVERIFY(!l_other->hasSanction("muted"));

    // Another address, but the same machine.
    akashi::ClientSession *l_again = l_rig.join("10.0.0.3", "machine");
    QVERIFY(l_again->hasSanction("muted"));

    QCOMPARE(l_rig.service->removeSanction(l_again->ipid(), "muted").size(), 2);
    QVERIFY(!l_first->hasSanction("muted"));
    QVERIFY(!l_again->hasSanction("muted"));
    QVERIFY(!l_rig.join("10.0.0.1", "machine")->hasSanction("muted"));
}

void tst_ModerationService::theIssuerIsLeftAlone()
{
    Rig l_rig("test_moderation_issuer");
    akashi::ClientSession *l_target = l_rig.join("10.0.0.1", "one");
    akashi::ClientSession *l_issuer = l_rig.join("10.0.0.1", "two");
    const auto l_affected = l_rig.service->applySanction(l_target->ipid(), l_target->hwid(), "muted", "mod", std::nullopt, {}, l_issuer);
    QCOMPARE(l_affected, QList<akashi::ClientSession *>{l_target});
    QVERIFY(!l_issuer->hasSanction("muted"));
}

void tst_ModerationService::charcursesBringTheirCharacters()
{
    Rig l_rig("test_moderation_charcurse");
    akashi::ClientSession *l_target = l_rig.join("10.0.0.1", "machine");
    l_rig.service->applySanction(l_target->ipid(), l_target->hwid(), akashi::sanction::charcurse, "mod", std::nullopt, "maya,Phoenix");
    QCOMPARE(l_target->charCurseList(), QList<int>({2, 0}));
    l_rig.service->removeSanction(l_target->ipid(), akashi::sanction::charcurse);
    QVERIFY(l_target->charCurseList().isEmpty());
}

void tst_ModerationService::kicksEveryoneBehindAnAddress()
{
    Rig l_rig("test_moderation_kick");
    const QString l_ipid = l_rig.join("10.0.0.1", "one")->ipid();
    l_rig.join("10.0.0.1", "two");
    l_rig.join("10.0.0.2", "three");
    QCOMPARE(l_rig.service->kick(l_ipid, "spam", "modbot"), 2);
    QCOMPARE(l_rig.connections[0]->written.last(), akashi::Packet("KK", {"spam"}));
    QCOMPARE(l_rig.connections[1]->written.last(), akashi::Packet("KK", {"spam"}));
    QVERIFY(l_rig.connections[2]->written.isEmpty());
    QCOMPARE(l_rig.events, QStringList{akashi::KickIssuedEvent::id});
}

void tst_ModerationService::bansEveryMachineOnce()
{
    Rig l_rig("test_moderation_ban");
    const QString l_ipid = l_rig.join("10.0.0.1", "one")->ipid();
    l_rig.join("10.0.0.1", "one");
    l_rig.join("10.0.0.1", "two");
    QCOMPARE(l_rig.service->ban(l_ipid, 60, "spam", "modbot"), 3);
    QCOMPARE(l_rig.service->banHistory(l_ipid).size(), 2);
    QCOMPARE(l_rig.events, QStringList{akashi::BanIssuedEvent::id});

    // Nobody is online, and the ban is stored all the same.
    QCOMPARE(l_rig.service->ban("nobody", 60, "spam", "modbot"), 0);
    QCOMPARE(l_rig.service->banHistory("nobody").size(), 1);
}

void tst_ModerationService::whoLeftCanStillBeBanned()
{
    Rig l_rig("test_moderation_left");
    akashi::ClientSession *l_client = l_rig.join("10.0.0.1", "one");
    l_client->setCharacter("Phoenix");
    const QString l_ipid = l_client->ipid();
    l_rig.service->rememberLeft(*l_client);
    l_rig.players.removeSession(0);
    delete l_client;

    QString l_error;
    QVERIFY(!l_rig.service->findPerson("0", l_error));
    QVERIFY2(l_error.contains("Phoenix") && l_error.contains("L1"), qPrintable(l_error));
    const auto l_person = l_rig.service->findPerson("L1", l_error);
    QVERIFY(l_person);
    // Came back from another address with the same computer.
    l_rig.join("10.0.0.2", "one");
    QCOMPARE(l_rig.service->banPlayers(*l_person, 60, "spam", "mod", "forever").clients_kicked, 1);
    const auto l_bans = l_rig.db->banInfo("ipid", l_ipid);
    QCOMPARE(l_bans.size(), 1);
    QCOMPARE(l_bans.first().hdid, QString("one"));
    QCOMPARE(l_bans.first().ip, QHostAddress("10.0.0.1"));
    QCOMPARE(l_rig.db->banInfo("ipid", l_rig.db->fullIpidOf(QHostAddress("10.0.0.2"))).size(), 1);
    QCOMPARE(l_rig.db->entriesOfBan(l_bans.first().id).size(), 2);
}

void tst_ModerationService::peopleAreNamedInEveryWay()
{
    Rig l_rig("test_moderation_names");
    const akashi::ClientSession *l_client = l_rig.join("10.0.0.1", "one");
    QString l_error;
    const auto l_by_id = l_rig.service->findPerson("0", l_error);
    QVERIFY(l_by_id && l_by_id->client_id == 0 && l_by_id->ipid == l_client->ipid());
    const auto l_by_ipid = l_rig.service->findPerson(l_client->ipid().toUpper(), l_error);
    QVERIFY(l_by_ipid && l_by_ipid->client_id == -1 && l_by_ipid->hwid == "one");
    // Only digits, but too long for an ID.
    const auto l_unknown = l_rig.service->findPerson("12345678", l_error);
    QVERIFY(l_unknown && !l_unknown->was_seen && l_unknown->ipid == "12345678");
    for (const QString &l_wrong : {"12", "L7", "Phoenix", "", "-1", "12345", "1234abcd56"}) {
        l_error.clear();
        QVERIFY2(!l_rig.service->findPerson(l_wrong, l_error) && !l_error.isEmpty(), qPrintable(l_wrong));
    }

    // The hardware id, also one that looks like an IPID.
    const auto l_by_hwid = l_rig.service->findPerson("one", l_error);
    QVERIFY(l_by_hwid && l_by_hwid->ipid == l_client->ipid());
    const akashi::ClientSession *l_web = l_rig.join("10.0.0.2", "12ab34cd");
    const auto l_web_person = l_rig.service->findPerson("12ab34cd", l_error);
    QVERIFY(l_web_person && l_web_person->ipid == l_web->ipid());

    // Nobody here has these. Two of them are still two people.
    const QString l_first = "S-1-5-21-1111111111-1";
    const QString l_second = "S-1-5-21-2222222222-2";
    for (const QString &l_hwid : {l_first, l_second}) {
        const auto l_person = l_rig.service->findPerson(l_hwid, l_error);
        QVERIFY(l_person && l_person->ipid.isEmpty() && l_person->hwid == l_hwid);
        const auto l_result = l_rig.service->banPlayers(*l_person, 60, "spam", "mod", "forever");
        QVERIFY(l_result.saved);
        QCOMPARE(l_result.clients_kicked, 0);
        QVERIFY(l_rig.db->isHDIDBanned(l_hwid).first);
        QCOMPARE(l_rig.db->banInfo("hdid", l_hwid).size(), 1);
    }
    QVERIFY(l_rig.db->banInfo("ipid", "").isEmpty());

    // A short one counts when a ban has it.
    QVERIFY(!l_rig.service->findPerson("TROLL", l_error));
    QVERIFY(l_rig.db->addBan({.ipid = "", .ip = {}, .hdid = "TROLL", .time = 1, .reason = "", .duration = 1, .id = 0, .moderator = "", .full_ipid = ""}));
    QVERIFY(l_rig.service->findPerson("TROLL", l_error));
}

} // namespace unittests
} // namespace tests

QTEST_GUILESS_MAIN(tests::unittests::tst_ModerationService)

#include "tst_moderation_service.moc"
