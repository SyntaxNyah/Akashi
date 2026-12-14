// AI-generated: written by Claude.
#include "core/core_rules.h"
#include "core/player_directory.h"
#include "world/area.h"
#include "world/evidence_store.h"
#include "world/floor.h"
#include "world/rule_registry.h"
#include "world/world.h"

#include <QFile>
#include <QRegularExpression>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

namespace tests {
namespace unittests {

class tst_World : public QObject
{
    Q_OBJECT

  private Q_SLOTS:
    void areaReportsRealChangesOnly();
    void areaTracksPlayersAndCharacters();
    void areaManagesOwnersAndInvitations();
    void visibilityDefaultsToTheWholeFloor();
    void floorDefaultsMatchToday();
    void evidenceStoreNumbersItemsPerViewer();
    void evidenceStoreIgnoresIndexesOutOfBounds();
    void taggedDescriptionOnlyRewritesUntaggedHiddenItems();
    void createRefusesBlankNamesAndUnknownFloors();
    void renamesRefuseInvalidIdsAndNames();
    void removeAreaRefusesItsGuards();
    void removeFloorRefusesItsGuards();
    void checkCharacterKeepsToAreaOrFloor();
    void aRuleNameBelongsToTheFirst();
    void rulesWaitForTheirPlugin();
    void configRulesForUnknownScopesAttachNothing();
};

void tst_World::areaReportsRealChangesOnly()
{
    akashi::Area l_area(0, "Courtroom", 0, 0);
    QSignalSpy l_status(&l_area, &akashi::Area::statusChanged);
    QSignalSpy l_lock(&l_area, &akashi::Area::lockStateChanged);
    QSignalSpy l_count(&l_area, &akashi::Area::playerCountChanged);

    l_area.setStatus("CASING");
    l_area.setStatus("CASING");
    l_area.setLockState(akashi::Area::LockState::Spectatable);
    l_area.addIdentity(4);
    l_area.addIdentity(4);

    QCOMPARE(l_status.size(), 1);
    QCOMPARE(l_lock.size(), 1);
    QCOMPARE(l_count.size(), 1);
    QCOMPARE(l_count[0][0].toInt(), 1);

    const QString l_custom = "Chapter 3 - The Cursed Courtroom Returns";
    l_area.setStatus(l_custom);
    QCOMPARE(l_area.status(), l_custom.left(30));
    QCOMPARE(l_area.status().size(), 30);
}

void tst_World::areaTracksPlayersAndCharacters()
{
    akashi::Area l_area(0, "Courtroom", 0, 0);
    l_area.addIdentity(4);
    l_area.addIdentity(7);
    l_area.removeIdentity(4);

    QCOMPARE(l_area.identities(), QVector<int>({7}));
    QCOMPARE(l_area.playerCount(), 1);

    QVERIFY(l_area.takeCharacter(2));
    QVERIFY(!l_area.takeCharacter(2));
    l_area.releaseCharacter(2);
    QVERIFY(l_area.takeCharacter(2));
}

void tst_World::areaManagesOwnersAndInvitations()
{
    akashi::Area l_area(0, "Courtroom", 0, 0);
    QSignalSpy l_owners(&l_area, &akashi::Area::ownersChanged);

    l_area.addOwner(4);
    l_area.addOwner(4);
    QVERIFY(l_area.hasOwners());
    // Becoming an owner includes the invitation.
    QVERIFY(l_area.invited().contains(4));

    // The area frees itself when its last owner leaves it locked.
    l_area.setLockState(akashi::Area::LockState::Locked);
    QCOMPARE(l_area.removeOwner(4), akashi::Area::OwnerRemoval::RemovedAndUnlocked);
    QVERIFY(!l_area.hasOwners());
    QCOMPARE(l_area.lockState(), akashi::Area::LockState::Free);
    QVERIFY(!l_area.invited().contains(4));
    // Removing them again is a refusal, not a quiet success.
    QCOMPARE(l_area.removeOwner(4), akashi::Area::OwnerRemoval::NotAnOwner);
    QCOMPARE(l_owners.size(), 2);

    QVERIFY(l_area.invite(7));
    QVERIFY(!l_area.invite(7));
    QVERIFY(l_area.uninvite(7));
    QVERIFY(!l_area.uninvite(7));
}

void tst_World::visibilityDefaultsToTheWholeFloor()
{
    akashi::Area l_area(3, "Basement", 1, 2);

    QVERIFY(l_area.visibleAreas().isEmpty());
    l_area.setVisibleAreas({3, 4});
    QCOMPARE(l_area.visibleAreas(), QSet<int>({3, 4}));

    QCOMPARE(l_area.floorId(), 1);
    QCOMPARE(l_area.x(), 2);
}

void tst_World::floorDefaultsMatchToday()
{
    akashi::Floor l_floor;

    QVERIFY(l_floor.area_ids.isEmpty());
    QVERIFY(l_floor.rules.isEmpty());
}

void tst_World::evidenceStoreNumbersItemsPerViewer()
{
    akashi::EvidenceStore l_store;
    l_store.setAccess(akashi::EvidenceStore::Access::HiddenCm);
    l_store.append({"Sword", "<owner=def>\nA sword.", "sword.png"});
    l_store.append({"Photo", "Everyone sees this.", "photo.png"});
    l_store.append({"Contract", "<owner=pro>\nSigned.", "contract.png"});
    l_store.append({"Key", "<owner=all>\nRevealed.", "key.png"});

    QCOMPARE(l_store.visibleItems(true, "wit").size(), 4);
    QCOMPARE(l_store.visibleItems(false, "def").size(), 3);
    QCOMPARE(l_store.visibleItems(false, "pro").size(), 3);

    QCOMPARE(l_store.itemIndexByVisibleIndex(2, false, "def"), 1);
    QCOMPARE(l_store.itemIndexByVisibleIndex(3, false, "def"), 3);
    QCOMPARE(l_store.itemIndexByVisibleIndex(2, false, "pro"), 2);

    QCOMPARE(l_store.visibleIndexByItemIndex(2, false, "pro"), 2);
    QCOMPARE(l_store.visibleIndexByItemIndex(2, false, "def"), 0);

    for (int l_position = 1; l_position <= 3; l_position++) {
        const int l_real = l_store.itemIndexByVisibleIndex(l_position, false, "def");
        QCOMPARE(l_store.visibleIndexByItemIndex(l_real, false, "def"), l_position);
    }

    QCOMPARE(l_store.itemIndexByVisibleIndex(4, false, "def"), -1);

    l_store.setAccess(akashi::EvidenceStore::Access::FreeForAll);
    QCOMPARE(l_store.itemIndexByVisibleIndex(3, false, "def"), 2);
}

static QString writeRulesFile(QTemporaryDir &f_dir, const QByteArray &f_json)
{
    const QString l_path = f_dir.filePath(QStringLiteral("areas.json"));
    // Fails the test here instead of returning a silent empty path.
    QFile l_file(l_path);
    if (!QTest::qVerify(l_file.open(QIODevice::WriteOnly | QIODevice::Text), "l_file.open(QIODevice::WriteOnly | QIODevice::Text)", qPrintable(l_path), __FILE__, __LINE__)) {
        return {};
    }
    l_file.write(f_json);
    return l_path;
}

// Hall (0) and Annex (1) on the floor Yard, Loft (2) on Attic, and the rules of
// the server.
struct RuleRig
{
    akashi::RuleRegistry registry;
    QSettings areas_ini{QStringLiteral("tst_world_blank_areas.ini"), QSettings::IniFormat};
    akashi::World world{&registry, &areas_ini};
    akashi::PlayerDirectory players;
    QTemporaryDir dir;

    RuleRig()
    {
        akashi::addCoreRules({.players = &players, .world = &world}, registry);
        world.createFloor(QStringLiteral("Yard"));
        world.renameArea(0, QStringLiteral("Hall"));
        world.createArea(QStringLiteral("Annex"), 0);
        world.createFloor(QStringLiteral("Attic"));
        world.renameArea(2, QStringLiteral("Loft"));
    }

    QString writeRules(const QByteArray &f_json) { return writeRulesFile(dir, f_json); }
    akashi::Refusal ask(const akashi::RuleFunction &f_rule, int f_area, const QVariantMap &f_values) const
    {
        return std::get<akashi::ActionCheck>(f_rule)({.action = "test", .actor = {}, .area_id = f_area, .values = f_values, .original = {}});
    }
    bool addDance(const QString &f_owner)
    {
        const akashi::RuleFactory<akashi::ActionDone> l_factory = [this](const QVariantMap &) { return [this](const akashi::ActionInfo &) { ++dances; }; };
        return registry.add("dance", l_factory, f_owner);
    }
    int dances = 0;
};

void tst_World::checkCharacterKeepsToAreaOrFloor()
{
    RuleRig l_rig;
    l_rig.world.areaById(0)->takeCharacter(2);
    const auto l_rule = [&](const QVariantMap &f_settings) { return l_rig.registry.build("check_character", f_settings); };
    const QVariantMap l_taken{{"character_id", 2}};

    // Without a message nobody is told why.
    const akashi::RuleFunction l_area = l_rule({});
    QCOMPARE(l_rig.ask(l_area, 0, l_taken), akashi::Refusal(QString()));
    QVERIFY(!l_rig.ask(l_area, 1, l_taken));
    QVERIFY(!l_rig.ask(l_area, 0, {{"character_id", -1}}));
    QVERIFY(!l_rig.ask(l_area, 0, {}));

    const akashi::RuleFunction l_floor = l_rule({{"policy", "unique_on_floor"}, {"message", "One Phoenix per floor."}});
    QCOMPARE(l_rig.ask(l_floor, 1, l_taken), akashi::Refusal("One Phoenix per floor."));
    QVERIFY(!l_rig.ask(l_floor, 2, l_taken));
    QVERIFY(!l_rig.ask(l_floor, 1, {{"character_id", 3}}));
}

void tst_World::aRuleNameBelongsToTheFirst()
{
    RuleRig l_rig;
    QVERIFY(l_rig.addDance("first"));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Refused the rule \"dance\" from \"second\""));
    QVERIFY(!l_rig.addDance("second"));
    QCOMPARE(l_rig.registry.stepOf("dance"), akashi::RuleStep::Done);
    QCOMPARE(l_rig.registry.stepOf("block"), akashi::RuleStep::Check);
    QCOMPARE(l_rig.registry.stepOf("strip_shouts"), akashi::RuleStep::Change);

    // The function does nothing once its plugin is stopped.
    const akashi::RuleFunction l_function = l_rig.registry.build("dance", {});
    std::get<akashi::ActionDone>(l_function)({});
    l_rig.registry.unregisterAll("first");
    std::get<akashi::ActionDone>(l_function)({});
    QCOMPARE(l_rig.dances, 1);
    QVERIFY(!l_rig.registry.knows("dance"));
    QCOMPARE(l_rig.registry.build("dance", {}).index(), size_t(0));
    QVERIFY(l_rig.addDance("second"));
}

void tst_World::rulesWaitForTheirPlugin()
{
    RuleRig l_rig;
    QVector<akashi::AreaRule> &l_rules = l_rig.world.floorById(0)->rules;
    const auto l_count = l_rules.size();
    QSignalSpy l_read(&l_rig.world, &akashi::World::rulesRead);
    l_rig.world.applyConfigRules(l_rig.writeRules(R"({"floors": {"Yard": {"rules": {"entered_area": [{"rule": "dance", "steps": "3"}]}}}})"));
    QCOMPARE(l_read.size(), 1);
    const auto l_run = [&] {
        const auto l_found = l_rig.world.rulesFor(*l_rig.world.areaById(0), {.action = "entered_area", .actor = {}, .area_id = 0, .values = {}, .original = {}});
        for (const akashi::AreaRule &l_rule : l_found) {
            if (const auto *l_function = std::get_if<akashi::ActionDone>(&l_rule.function)) {
                (*l_function)({});
            }
        }
    };
    l_run();
    QCOMPARE(l_rig.dances, 0);

    // The plugin starts, stops and starts again.
    for (int i = 1; i <= 2; ++i) {
        QVERIFY(l_rig.addDance("plugin"));
        l_rig.world.connectRules();
        l_run();
        QCOMPARE(l_rig.dances, i);
        l_rules.append({.action = "entered_area", .rule = "dance", .settings = {}, .owner_id = "plugin", .function = {}});
        QCOMPARE(l_rig.registry.detach("plugin", l_rules), 2);
        l_rig.registry.unregisterAll("plugin");
        l_run();
        QCOMPARE(l_rig.dances, i);
        // Only what it attached itself is gone.
        QCOMPARE(l_rules.size(), l_count + 1);
        QCOMPARE(l_rules.last().settings.value("steps").toString(), QString("3"));
    }
}

void tst_World::evidenceStoreIgnoresIndexesOutOfBounds()
{
    akashi::EvidenceStore l_store;
    l_store.append({"Sword", "A sword.", "sword.png"});
    l_store.append({"Photo", "A photo.", "photo.png"});

    l_store.remove(-1);
    l_store.remove(2);
    l_store.replace(-1, {"Fake", "Fake.", "fake.png"});
    l_store.replace(2, {"Fake", "Fake.", "fake.png"});
    l_store.swap(-1, 0);
    l_store.swap(0, 2);
    l_store.swap(-2, 5);
    l_store.revealToAll(-1);
    l_store.revealToAll(2);

    QCOMPARE(l_store.itemCount(), 2);
    QCOMPARE(l_store.items().at(0).name, QString("Sword"));
    QCOMPARE(l_store.items().at(0).description, QString("A sword."));
    QCOMPARE(l_store.items().at(1).name, QString("Photo"));
    QCOMPARE(l_store.items().at(1).description, QString("A photo."));
}

void tst_World::taggedDescriptionOnlyRewritesUntaggedHiddenItems()
{
    akashi::EvidenceStore l_store;

    // Outside hidden mode nothing is rewritten, whatever the access level.
    QCOMPARE(l_store.taggedDescription("Sharp."), QString("Sharp."));
    l_store.setAccess(akashi::EvidenceStore::Access::Mod);
    QCOMPARE(l_store.taggedDescription("Sharp."), QString("Sharp."));
    l_store.setAccess(akashi::EvidenceStore::Access::Cm);
    QCOMPARE(l_store.taggedDescription("Sharp."), QString("Sharp."));

    // Hidden mode tags the untagged once and never doubles an existing tag.
    l_store.setAccess(akashi::EvidenceStore::Access::HiddenCm);
    QCOMPARE(l_store.taggedDescription("Sharp."), QString("<owner=all>\nSharp."));
    QCOMPARE(l_store.taggedDescription("<owner=all>\nSharp."), QString("<owner=all>\nSharp."));
    QCOMPARE(l_store.taggedDescription("<owner=def>\nSharp."), QString("<owner=def>\nSharp."));
}

// Two floors with one area each and no registered rules: the
// smallest world the reshaping guards can be probed on.
static akashi::World *buildBareWorld(akashi::RuleRegistry &f_registry, QObject *f_parent)
{
    static QSettings s_bare_ini(QStringLiteral("tst_world_bare_areas.ini"), QSettings::IniFormat);
    auto *l_world = new akashi::World(&f_registry, &s_bare_ini, f_parent);
    l_world->createFloor(QStringLiteral("Ground"));
    l_world->createFloor(QStringLiteral("Cellar"));
    return l_world;
}

void tst_World::createRefusesBlankNamesAndUnknownFloors()
{
    akashi::RuleRegistry l_registry;
    QObject l_parent;
    akashi::World *l_world = buildBareWorld(l_registry, &l_parent);

    QCOMPARE(l_world->createArea(QStringLiteral("Annex"), 9), -1);
    QCOMPARE(l_world->createArea(QStringLiteral("Annex"), -1), -1);
    QCOMPARE(l_world->createArea(QStringLiteral("   "), 0), -1);
    // Floor names collide in any letter case.
    QCOMPARE(l_world->createFloor(QStringLiteral("ground")), -1);
    QCOMPARE(l_world->createFloor(QString()), -1);

    QCOMPARE(l_world->areaCount(), 2);
    QCOMPARE(l_world->floorCount(), 2);
}

void tst_World::renamesRefuseInvalidIdsAndNames()
{
    akashi::RuleRegistry l_registry;
    QObject l_parent;
    akashi::World *l_world = buildBareWorld(l_registry, &l_parent);

    // Areas: unknown ids and blank names refuse without touching anything.
    QVERIFY(!l_world->renameArea(9, QStringLiteral("Vault")));
    QVERIFY(!l_world->renameArea(-1, QStringLiteral("Vault")));
    QVERIFY(!l_world->renameArea(0, QStringLiteral("   ")));
    QCOMPARE(l_world->areaName(0), QString("Unnamed Area"));

    // Floors add name collisions to that - including the floor's own
    // current name, in any letter case.
    QVERIFY(!l_world->renameFloor(9, QStringLiteral("Attic")));
    QVERIFY(!l_world->renameFloor(0, QString()));
    QVERIFY(!l_world->renameFloor(0, QStringLiteral("cellar")));
    QVERIFY(!l_world->renameFloor(0, QStringLiteral("Ground")));
    QCOMPARE(l_world->floorById(0)->name, QString("Ground"));

    // A fresh name still lands on both.
    QVERIFY(l_world->renameFloor(0, QStringLiteral("Lobby")));
    QCOMPARE(l_world->floorById(0)->name, QString("Lobby"));
    QVERIFY(l_world->renameArea(0, QStringLiteral("Vault")));
    QCOMPARE(l_world->areaName(0), QString("Vault"));
}

void tst_World::removeAreaRefusesItsGuards()
{
    akashi::RuleRegistry l_registry;
    QObject l_parent;
    akashi::World *l_world = buildBareWorld(l_registry, &l_parent);
    QCOMPARE(l_world->areaCount(), 2);

    // An id that names no area refuses and maps nothing.
    QVector<int> l_mapping;
    auto l_refusal = l_world->removeArea(9, l_mapping);
    QVERIFY(l_refusal.has_value());
    QCOMPARE(*l_refusal, QString("There is no area with that ID."));
    QVERIFY(l_mapping.isEmpty());
    QCOMPARE(l_world->areaCount(), 2);

    // The floor's only area must stay; the floor is the removable unit.
    l_refusal = l_world->removeArea(0, l_mapping);
    QVERIFY(l_refusal.has_value());
    QCOMPARE(*l_refusal, QString("A floor needs at least one area; remove the floor instead."));
    QCOMPARE(l_world->areaCount(), 2);

    // An occupied area stays put too.
    QCOMPARE(l_world->createArea(QStringLiteral("Annex"), 0), 2);
    l_world->areaById(2)->addIdentity(7);
    l_refusal = l_world->removeArea(2, l_mapping);
    QVERIFY(l_refusal.has_value());
    QCOMPARE(*l_refusal, QString("That area is not empty."));
    QCOMPARE(l_world->areaCount(), 3);
    QVERIFY(l_mapping.isEmpty());

    // The player was the only obstacle.
    l_world->areaById(2)->removeIdentity(7);
    QVERIFY(!l_world->removeArea(2, l_mapping).has_value());
    QCOMPARE(l_world->areaCount(), 2);
}

void tst_World::removeFloorRefusesItsGuards()
{
    akashi::RuleRegistry l_registry;
    QObject l_parent;
    akashi::World *l_world = buildBareWorld(l_registry, &l_parent);

    QVector<int> l_mapping;
    auto l_refusal = l_world->removeFloor(9, l_mapping);
    QVERIFY(l_refusal.has_value());
    QCOMPARE(*l_refusal, QString("There is no floor with that ID."));

    // A floor with anyone on it stays.
    l_world->areaById(1)->addIdentity(4);
    l_refusal = l_world->removeFloor(1, l_mapping);
    QVERIFY(l_refusal.has_value());
    QCOMPARE(*l_refusal, QString("Not every area on that floor is empty."));
    QCOMPARE(l_world->floorCount(), 2);
    QVERIFY(l_mapping.isEmpty());

    // Emptied it goes - and the survivor then refuses as the last floor.
    l_world->areaById(1)->removeIdentity(4);
    QVERIFY(!l_world->removeFloor(1, l_mapping).has_value());
    QCOMPARE(l_world->floorCount(), 1);
    l_refusal = l_world->removeFloor(0, l_mapping);
    QVERIFY(l_refusal.has_value());
    QCOMPARE(*l_refusal, QString("The last floor cannot be removed."));
    QCOMPARE(l_world->floorCount(), 1);
    QCOMPARE(l_world->areaCount(), 1);
}

void tst_World::configRulesForUnknownScopesAttachNothing()
{
    RuleRig l_rig;
    const auto l_yard_count = l_rig.world.floorById(0)->rules.size();
    const auto l_attic_count = l_rig.world.floorById(1)->rules.size();
    // Both warn, and land on no other floor or area.
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("unknown floor.*Penthouse")));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("unknown area .9:Nowhere")));
    l_rig.world.applyConfigRules(l_rig.writeRules(R"({
        "floors": {"Penthouse": {"rules": {"say_ic": [{"rule": "block"}]}}},
        "9:Nowhere": {"rules": {"say_ic": [{"rule": "block"}]}}
    })"));
    QCOMPARE(l_rig.world.floorById(0)->rules.size(), l_yard_count);
    QCOMPARE(l_rig.world.floorById(1)->rules.size(), l_attic_count);
    for (akashi::Area *l_area : l_rig.world.areas()) {
        QVERIFY(l_area->rules().isEmpty());
    }
}

}
}

QTEST_GUILESS_MAIN(tests::unittests::tst_World)

#include "tst_world.moc"
