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

} // namespace unittests
} // namespace tests

QTEST_GUILESS_MAIN(tests::unittests::tst_ModerationService)

#include "tst_moderation_service.moc"
