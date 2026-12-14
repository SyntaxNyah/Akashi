// AI-generated: written by Claude.
#include "akashi/command_context.h"
#include "akashi/command_spec.h"
#include "core/command_service.h"
#include "core/permission_registry.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTest>

using akashi::AclRole;

namespace tests {
namespace unittests {

class tst_CommandRegistry : public QObject
{
    Q_OBJECT

  private Q_SLOTS:
    void registerAndLookup();
    void lookupByAlias();
    void caseInsensitiveLookup();
    void duplicateRegistrationFails();
    void collidingAliasRegistrationFails();
    void unregisterByOwner();
    void unregisterUnknownOwnerIsANoOp();
    void containsCheck();
    void commandNamesList();

    void aclRoleStringCanPerform();
    void aclRoleSuperWildcard();
    void aclRoleEmptyIsNone();

    void applyExtensionsAddsAliases();
    void applyExtensionsOverridesPermissions();
    void applyExtensionsParsesAndGroupsAndValidates();
    void requirementGroupsExpressAnd();
    void shadowsStackOrderAndSweep();
    void applyExtensionsSkipsUnknownCommand();
    void applyExtensionsSkipsCollidingAlias();
    void applyExtensionsMissingFileIsNoop();
    void applyExtensionsSilentlySkipsSameCommandAlias();

    void canUseMirrorsTheDispatcher();
    void canUseChecksEveryVariantForm();
    void describesCommandsForClients();

    void describesTheValuesOfLists();
    void variantMatchPicksByArgCount();
    void registerCommandValidatesVariants();
    void registerVariantAppendsRestrictedForm();
    void registerVariantRefusals();
    void registerVariantRejectsMalformedForms();
    void unregisterAllSweepsAddedVariants();
    void applyExtensionsOverridesVariantPermissions();
    void commandsHaveGroups();
};

// A two-form command like /listperms: a free self form and a restricted
// one-or-more-argument form.
static akashi::CommandSpec makeVariantSpec(const QString &f_name)
{
    return akashi::CommandSpec{
        .name = f_name,
        .usage = "/" + f_name + " [target]",
        .variants = {
            {QStringLiteral("own"), 0, 0, {}, {}, {}, [](akashi::CommandContext &) {}},
            {QStringLiteral("user"), 1, -1, {QStringLiteral("modify_users")}, {}, {}, [](akashi::CommandContext &) {}},
        },
    };
}

void tst_CommandRegistry::registerAndLookup()
{
    akashi::CommandService l_registry;
    bool l_handler_called = false;
    akashi::CommandSpec l_spec{QStringLiteral("test"), {}, {}, 0, {}, {}};
    QVERIFY(l_registry.registerCommand(l_spec, [&](akashi::CommandContext &) { l_handler_called = true; }));
    QVERIFY(l_registry.contains("test"));

    if (auto l_found = l_registry.spec("test")) {
        QCOMPARE(l_found->name, QStringLiteral("test"));
    }
    else {
        QFAIL("spec not found");
    }

    auto l_handler = l_registry.handler("test");
    QVERIFY(l_handler);
}

void tst_CommandRegistry::lookupByAlias()
{
    akashi::CommandService l_registry;
    akashi::CommandSpec l_spec{QStringLiteral("getarea"), {QStringLiteral("ga")}, {}, 0, {}, {}};
    QVERIFY(l_registry.registerCommand(l_spec, [](akashi::CommandContext &) {}));

    QVERIFY(l_registry.contains("ga"));
    if (auto l_found = l_registry.spec("ga")) {
        QCOMPARE(l_found->name, QStringLiteral("getarea"));
    }
    else {
        QFAIL("alias lookup failed");
    }
}

void tst_CommandRegistry::caseInsensitiveLookup()
{
    akashi::CommandService l_registry;
    akashi::CommandSpec l_spec{QStringLiteral("GetArea"), {}, {}, 0, {}, {}};
    QVERIFY(l_registry.registerCommand(l_spec, [](akashi::CommandContext &) {}));
    QVERIFY(l_registry.contains("getarea"));
    QVERIFY(l_registry.contains("GETAREA"));
}

void tst_CommandRegistry::duplicateRegistrationFails()
{
    akashi::CommandService l_registry;
    akashi::CommandSpec l_spec{QStringLiteral("test"), {}, {}, 0, {}, {}};
    QVERIFY(l_registry.registerCommand(l_spec, [](akashi::CommandContext &) {}));
    QVERIFY(!l_registry.registerCommand(l_spec, [](akashi::CommandContext &) {}));
}

void tst_CommandRegistry::collidingAliasRegistrationFails()
{
    akashi::CommandService l_registry;
    akashi::CommandSpec l_first{QStringLiteral("kick"), {QStringLiteral("k")}, {}, 0, {}, {}};
    QVERIFY(l_registry.registerCommand(l_first, [](akashi::CommandContext &) {}));

    // A new command whose name shadows an existing alias is refused.
    akashi::CommandSpec l_name_clash{QStringLiteral("k"), {}, {}, 0, {}, {}};
    QVERIFY(!l_registry.registerCommand(l_name_clash, [](akashi::CommandContext &) {}));

    // So is one whose alias shadows an existing command name.
    akashi::CommandSpec l_alias_clash{QStringLiteral("boot"), {QStringLiteral("kick")}, {}, 0, {}, {}};
    QVERIFY(!l_registry.registerCommand(l_alias_clash, [](akashi::CommandContext &) {}));

    // The refusal leaves nothing behind - not even the fresh name.
    QVERIFY(!l_registry.contains("boot"));
    QCOMPARE(l_registry.spec("k")->name, QStringLiteral("kick"));
}

void tst_CommandRegistry::unregisterByOwner()
{
    akashi::CommandService l_registry;
    akashi::CommandSpec l_spec{QStringLiteral("test"), {QStringLiteral("t")}, {}, 0, {}, {}};
    QVERIFY(l_registry.registerCommand(
        l_spec, [](akashi::CommandContext &) {}, QStringLiteral("plugin_a")));
    QVERIFY(l_registry.contains("test"));
    QVERIFY(l_registry.contains("t"));

    l_registry.unregisterAll(QStringLiteral("plugin_a"));
    QVERIFY(!l_registry.contains("test"));
    QVERIFY(!l_registry.contains("t"));
}

void tst_CommandRegistry::unregisterUnknownOwnerIsANoOp()
{
    akashi::CommandService l_registry;
    akashi::CommandSpec l_spec{QStringLiteral("test"), {QStringLiteral("t")}, {}, 0, {}, {}};
    QVERIFY(l_registry.registerCommand(
        l_spec, [](akashi::CommandContext &) {}, QStringLiteral("plugin_a")));
    QVERIFY(l_registry.registerCommand(makeVariantSpec(QStringLiteral("listperms")), QStringLiteral("plugin_a")));

    l_registry.unregisterAll(QStringLiteral("nobody"));

    QVERIFY(l_registry.contains("test"));
    QVERIFY(l_registry.contains("t"));
    QCOMPARE(l_registry.spec("listperms")->variants.size(), 2);
}

void tst_CommandRegistry::containsCheck()
{
    akashi::CommandService l_registry;
    QVERIFY(!l_registry.contains("nonexistent"));
}

void tst_CommandRegistry::commandNamesList()
{
    akashi::CommandService l_registry;
    l_registry.registerCommand({QStringLiteral("alpha"), {}, {}, 0, {}, {}}, [](akashi::CommandContext &) {});
    l_registry.registerCommand({QStringLiteral("beta"), {}, {}, 0, {}, {}}, [](akashi::CommandContext &) {});

    QStringList l_names = l_registry.commandNames();
    QCOMPARE(l_names.size(), 2);
    QVERIFY(l_names.contains("alpha"));
    QVERIFY(l_names.contains("beta"));
}

void tst_CommandRegistry::aclRoleStringCanPerform()
{
    AclRole l_role;
    l_role.setPermission(QStringLiteral("kick"), true);
    l_role.setPermission(QStringLiteral("ban"), true);

    QVERIFY(l_role.canPerform(QStringLiteral("kick")));
    QVERIFY(l_role.canPerform(QStringLiteral("ban")));
    QVERIFY(!l_role.canPerform(QStringLiteral("mute")));
    QVERIFY(l_role.canPerform(QStringLiteral("none")));
    QVERIFY(l_role.canPerform(QStringLiteral("")));
}

void tst_CommandRegistry::aclRoleSuperWildcard()
{
    AclRole l_role;
    l_role.setPermission(QStringLiteral("super"), true);

    QVERIFY(l_role.canPerform(QStringLiteral("kick")));
    QVERIFY(l_role.canPerform(QStringLiteral("ban")));
    QVERIFY(l_role.canPerform(QStringLiteral("anything")));
}

void tst_CommandRegistry::aclRoleEmptyIsNone()
{
    AclRole l_role;
    QVERIFY(l_role.canPerform(QStringLiteral("none")));
    QVERIFY(l_role.canPerform(QStringLiteral("")));
    QVERIFY(!l_role.canPerform(QStringLiteral("kick")));
}

void tst_CommandRegistry::applyExtensionsAddsAliases()
{
    akashi::CommandService l_registry;
    l_registry.registerCommand({QStringLiteral("roll"), {}, {}, 0, {}, {}}, [](akashi::CommandContext &) {});

    QTemporaryDir l_dir;
    QVERIFY(l_dir.isValid());
    const QString l_path = l_dir.filePath(QStringLiteral("ext.json"));
    QFile l_file(l_path);
    QVERIFY(l_file.open(QIODevice::WriteOnly));
    l_file.write(R"({"roll": {"aliases": "r dice"}})");
    l_file.close();

    l_registry.applyExtensions(l_path);

    QVERIFY(l_registry.contains("r"));
    QVERIFY(l_registry.contains("dice"));
    auto l_spec = l_registry.spec("r");
    QVERIFY(l_spec.has_value());
    QCOMPARE(l_spec->name, QStringLiteral("roll"));
}

void tst_CommandRegistry::applyExtensionsOverridesPermissions()
{
    akashi::CommandService l_registry;
    l_registry.registerCommand({QStringLiteral("kick"), {}, {QStringLiteral("moderation.kick")}, 0, {}, {}}, [](akashi::CommandContext &) {});

    QTemporaryDir l_dir;
    QVERIFY(l_dir.isValid());
    const QString l_path = l_dir.filePath(QStringLiteral("ext.json"));
    QFile l_file(l_path);
    QVERIFY(l_file.open(QIODevice::WriteOnly));
    l_file.write(R"({"kick": {"permissions": "admin.kick super"}})");
    l_file.close();

    l_registry.applyExtensions(l_path);

    auto l_spec = l_registry.spec("kick");
    QVERIFY(l_spec.has_value());
    QCOMPARE(l_spec->permissions.names(), QStringList({QStringLiteral("admin.kick"), QStringLiteral("super")}));
}

void tst_CommandRegistry::applyExtensionsParsesAndGroupsAndValidates()
{
    akashi::CommandService l_registry;
    l_registry.registerCommand({QStringLiteral("probe"), {}, {QStringLiteral("kick")}, 0, {}, {}}, [](akashi::CommandContext &) {});

    QTemporaryDir l_dir;
    QVERIFY(l_dir.isValid());
    const auto l_write = [&l_dir](const char *f_name, const QByteArray &f_json) -> QString {
        const QString l_path = l_dir.filePath(f_name);
        QFile l_file(l_path);
        if (!l_file.open(QIODevice::WriteOnly)) {
            return {};
        }
        l_file.write(f_json);
        return l_path;
    };
    const auto l_known = [](const QString &f_permission) {
        static const QSet<QString> s_known{QStringLiteral("gamemaster"), QStringLiteral("kick"), QStringLiteral("ban")};
        return s_known.contains(f_permission);
    };

    // "gamemaster+kick ban" reads as (gamemaster AND kick) OR ban.
    l_registry.applyExtensions(l_write("groups.json", R"({"probe": {"permissions": "gamemaster+kick ban"}})"), l_known);
    auto l_spec = l_registry.spec("probe");
    QVERIFY(l_spec.has_value());
    QCOMPARE(l_spec->permissions.groups.size(), 2);
    QCOMPARE(l_spec->permissions.groups.at(0), QStringList({QStringLiteral("gamemaster"), QStringLiteral("kick")}));
    QCOMPARE(l_spec->permissions.groups.at(1), QStringList({QStringLiteral("ban")}));
    QCOMPARE(l_spec->permissions.describe(), QStringLiteral("gamemaster+kick, ban"));

    // An override naming an unknown permission is skipped whole - a
    // half-applied requirement could be softer than the author intended.
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("unknown permission")));
    l_registry.applyExtensions(l_write("typo.json", R"({"probe": {"permissions": "gamemaster+nosuchperm"}})"), l_known);
    l_spec = l_registry.spec("probe");
    QCOMPARE(l_spec->permissions.groups.size(), 2);
}

void tst_CommandRegistry::requirementGroupsExpressAnd()
{
    // A requirement is any-of over all-of groups; the dispatcher and
    // canUse share the same answer.
    const auto l_holding = [](const QStringList &f_held) {
        return [f_held](const QString &f_permission) { return f_held.contains(f_permission); };
    };
    akashi::RequiredPermissions l_required = akashi::RequiredPermissions::allOf({QStringLiteral("gamemaster"), QStringLiteral("kick")});
    l_required.groups.append(QStringList{QStringLiteral("super")});
    QVERIFY(l_required.passes(l_holding({QStringLiteral("gamemaster"), QStringLiteral("kick")})));
    QVERIFY(l_required.passes(l_holding({QStringLiteral("super")})));
    QVERIFY(!l_required.passes(l_holding({QStringLiteral("gamemaster")})));
    QVERIFY(!l_required.passes(l_holding({QStringLiteral("kick")})));
    QCOMPARE(l_required.names(), (QStringList{QStringLiteral("gamemaster"), QStringLiteral("kick"), QStringLiteral("super")}));

    // One name is a group of one, so the ordinary any-of case reads as a
    // plain list and decides the same way.
    const akashi::RequiredPermissions l_any{QStringLiteral("kick"), QStringLiteral("ban")};
    QVERIFY(l_any.passes(l_holding({QStringLiteral("kick")})));
    QVERIFY(l_any.passes(l_holding({QStringLiteral("ban")})));
    QVERIFY(!l_any.passes(l_holding({QStringLiteral("gamemaster")})));

    // No permissions means an open command.
    QVERIFY(akashi::RequiredPermissions().passes(l_holding({})));
    QCOMPARE(akashi::RequiredPermissions().describe(), QStringLiteral("nothing"));

    // A variant carrying a group limits canUse the same way.
    akashi::CommandService l_registry;
    akashi::CommandSpec l_spec;
    l_spec.name = QStringLiteral("restricted");
    l_spec.variants = {
        {.id = QStringLiteral("own"), .min_args = 1, .max_args = 1, .permissions = {QStringLiteral("gamemaster")}, .handler = [](akashi::CommandContext &) {}},
        {.id = QStringLiteral("cross"), .min_args = 2, .max_args = -1, .permissions = akashi::RequiredPermissions::allOf({QStringLiteral("gamemaster"), QStringLiteral("kick")}), .handler = [](akashi::CommandContext &) {}},
    };
    QVERIFY(l_registry.registerCommand(l_spec, QStringLiteral("core")));
    QVERIFY(l_registry.canUse(QStringLiteral("restricted"), l_holding({QStringLiteral("gamemaster")})));
    QVERIFY(!l_registry.canUse(QStringLiteral("restricted"), l_holding({QStringLiteral("kick")})));
}

void tst_CommandRegistry::shadowsStackOrderAndSweep()
{
    akashi::CommandService l_registry;
    l_registry.registerCommand({QStringLiteral("probe"), {QStringLiteral("prb")}, {}, 0, {}, {}}, [](akashi::CommandContext &) {}, QStringLiteral("core"));

    // An unknown command takes no shadow, and neither does a null one.
    QVERIFY(!l_registry.shadowCommand(QStringLiteral("nosuchverb"), 10, [](akashi::CommandContext &, const akashi::CommandNext &) {}, QStringLiteral("p1")));
    QVERIFY(!l_registry.shadowCommand(QStringLiteral("probe"), 10, {}, QStringLiteral("p1")));

    // Higher priority sits outermost; equal priorities keep registration
    // order; an alias resolves to the same stack.
    const auto l_noop = [](akashi::CommandContext &, const akashi::CommandNext &) {};
    QVERIFY(l_registry.shadowCommand(QStringLiteral("probe"), 10, l_noop, QStringLiteral("low")));
    QVERIFY(l_registry.shadowCommand(QStringLiteral("prb"), 20, l_noop, QStringLiteral("high_old")));
    QVERIFY(l_registry.shadowCommand(QStringLiteral("probe"), 20, l_noop, QStringLiteral("high_new")));
    QList<akashi::CommandShadow> l_stack = l_registry.shadowsOf(QStringLiteral("prb"));
    QCOMPARE(l_stack.size(), 3);
    QCOMPARE(l_stack.at(0).owner_id, QStringLiteral("high_old"));
    QCOMPARE(l_stack.at(1).owner_id, QStringLiteral("high_new"));
    QCOMPARE(l_stack.at(2).owner_id, QStringLiteral("low"));

    // A shadow leaves with its owner; the others keep their places.
    l_registry.unregisterAll(QStringLiteral("high_old"));
    l_stack = l_registry.shadowsOf(QStringLiteral("probe"));
    QCOMPARE(l_stack.size(), 2);
    QCOMPARE(l_stack.at(0).owner_id, QStringLiteral("high_new"));

    // The stack dies with its command, so a later command re-registered
    // under the same name starts unshadowed.
    l_registry.unregisterAll(QStringLiteral("core"));
    l_registry.registerCommand({QStringLiteral("probe"), {}, {}, 0, {}, {}}, [](akashi::CommandContext &) {}, QStringLiteral("core2"));
    QVERIFY(l_registry.shadowsOf(QStringLiteral("probe")).isEmpty());
}

void tst_CommandRegistry::applyExtensionsSkipsUnknownCommand()
{
    akashi::CommandService l_registry;
    l_registry.registerCommand({QStringLiteral("kick"), {}, {}, 0, {}, {}}, [](akashi::CommandContext &) {});

    QTemporaryDir l_dir;
    QVERIFY(l_dir.isValid());
    const QString l_path = l_dir.filePath(QStringLiteral("ext.json"));
    QFile l_file(l_path);
    QVERIFY(l_file.open(QIODevice::WriteOnly));
    l_file.write(R"({"nonexistent": {"aliases": "nx"}})");
    l_file.close();

    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("unknown command"));
    l_registry.applyExtensions(l_path);

    QVERIFY(!l_registry.contains("nx"));
}

void tst_CommandRegistry::applyExtensionsSkipsCollidingAlias()
{
    akashi::CommandService l_registry;
    l_registry.registerCommand({QStringLiteral("kick"), {QStringLiteral("k")}, {}, 0, {}, {}}, [](akashi::CommandContext &) {});
    l_registry.registerCommand({QStringLiteral("ban"), {}, {}, 0, {}, {}}, [](akashi::CommandContext &) {});

    QTemporaryDir l_dir;
    QVERIFY(l_dir.isValid());
    const QString l_path = l_dir.filePath(QStringLiteral("ext.json"));
    QFile l_file(l_path);
    QVERIFY(l_file.open(QIODevice::WriteOnly));
    l_file.write(R"({"ban": {"aliases": "k fresh"}})");
    l_file.close();

    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("collides"));
    l_registry.applyExtensions(l_path);

    QVERIFY(l_registry.contains("fresh"));
    QCOMPARE(l_registry.spec("fresh")->name, QStringLiteral("ban"));
    auto l_k_spec = l_registry.spec("k");
    QVERIFY(l_k_spec.has_value());
    QCOMPARE(l_k_spec->name, QStringLiteral("kick"));
}

void tst_CommandRegistry::applyExtensionsMissingFileIsNoop()
{
    akashi::CommandService l_registry;
    l_registry.registerCommand({QStringLiteral("test"), {}, {}, 0, {}, {}}, [](akashi::CommandContext &) {});

    l_registry.applyExtensions(QStringLiteral("/nonexistent/path/ext.json"));

    QVERIFY(l_registry.contains("test"));
}

void tst_CommandRegistry::applyExtensionsSilentlySkipsSameCommandAlias()
{
    akashi::CommandService l_registry;
    l_registry.registerCommand({QStringLiteral("roll"), {QStringLiteral("r")}, {}, 0, {}, {}}, [](akashi::CommandContext &) {});

    QTemporaryDir l_dir;
    QVERIFY(l_dir.isValid());
    const QString l_path = l_dir.filePath(QStringLiteral("ext.json"));
    QFile l_file(l_path);
    QVERIFY(l_file.open(QIODevice::WriteOnly));
    l_file.write(R"({"roll": {"aliases": "r dice"}})");
    l_file.close();

    l_registry.applyExtensions(l_path);

    QVERIFY(l_registry.contains("r"));
    QVERIFY(l_registry.contains("dice"));
    QCOMPARE(l_registry.spec("r")->name, QStringLiteral("roll"));
    QCOMPARE(l_registry.spec("dice")->name, QStringLiteral("roll"));
}

void tst_CommandRegistry::canUseMirrorsTheDispatcher()
{
    akashi::CommandService l_registry;
    akashi::CommandSpec l_open{QStringLiteral("about"), {}, {}, 0, {}, {}};
    akashi::CommandSpec l_restricted{QStringLiteral("ban"), {QStringLiteral("b")}, {QStringLiteral("ban")}, 3, {}, {}};
    QVERIFY(l_registry.registerCommand(l_open, [](akashi::CommandContext &) {}));
    QVERIFY(l_registry.registerCommand(l_restricted, [](akashi::CommandContext &) {}));

    const auto l_none = [](const QString &) { return false; };
    const auto l_mod = [](const QString &f_permission) { return f_permission == QStringLiteral("ban"); };

    // An empty permission list is open, exactly like the dispatcher.
    QVERIFY(l_registry.canUse("about", l_none));
    QVERIFY(!l_registry.canUse("ban", l_none));
    QVERIFY(l_registry.canUse("ban", l_mod));
    // Aliases resolve like every other lookup; unknown commands never pass.
    QVERIFY(l_registry.canUse("b", l_mod));
    QVERIFY(!l_registry.canUse("nosuch", l_mod));
}

void tst_CommandRegistry::canUseChecksEveryVariantForm()
{
    akashi::CommandService l_registry;
    QVERIFY(l_registry.registerCommand(makeVariantSpec(QStringLiteral("listperms")), QStringLiteral("core")));

    // The free self form opens the command even without modify_users.
    QVERIFY(l_registry.canUse("listperms", [](const QString &) { return false; }));

    const akashi::CommandSpec l_all_restricted{
        .name = QStringLiteral("uncm"),
        .variants = {
            {QStringLiteral("own"), 0, 0, {QStringLiteral("gamemaster")}, {}, {}, [](akashi::CommandContext &) {}},
            {QStringLiteral("other"), 1, -1, {QStringLiteral("remove_gamemaster")}, {}, {}, [](akashi::CommandContext &) {}},
        },
    };
    QVERIFY(l_registry.registerCommand(l_all_restricted, QStringLiteral("core")));

    QVERIFY(!l_registry.canUse("uncm", [](const QString &) { return false; }));
    // Any one passing form is enough.
    QVERIFY(l_registry.canUse("uncm", [](const QString &f_permission) { return f_permission == QStringLiteral("remove_gamemaster"); }));
}

void tst_CommandRegistry::describesCommandsForClients()
{
    akashi::CommandService l_registry;
    QVERIFY(l_registry.addArgumentType("player", "the ID of a player", [](const QString &, akashi::CommandCall &) { return akashi::ArgumentReading{}; }));
    const auto l_nothing = [](akashi::CommandContext &) {};
    const akashi::CommandSpec l_roll{
        .name = "roll",
        .aliases = {"r"},
        .description = "Rolls dice.",
        .arguments = {akashi::Argument::number("sides").between(1, 100).defaultsTo(6), akashi::Argument::rest("note").orNothing()}};
    QVERIFY(l_registry.registerCommand(l_roll, l_nothing));
    const akashi::CommandSpec l_cm{
        .name = "cm",
        .variants = {
            {.id = "self", .max_args = 0, .description = "You.", .handler = l_nothing},
            {.id = "other", .permissions = {QStringLiteral("gm")}, .handler = l_nothing, .arguments = {akashi::Argument::of("player", "who")}},
        }};
    QVERIFY(l_registry.registerCommand(l_cm, "core"));
    QVERIFY(l_registry.registerCommand({.name = "ban", .permissions = {QStringLiteral("ban")}}, l_nothing));

    const auto l_nobody = [](const QString &) { return false; };
    const auto l_text = [](const QJsonObject &f_object) { return QString::fromUtf8(QJsonDocument(f_object).toJson(QJsonDocument::Compact)); };
    QCOMPARE(l_text(l_registry.describe("r", l_nobody)),
             QString(R"({"aliases":["r"],"description":"Rolls dice.","forms":[{"arguments":[)"
                     R"({"default":"6","description":"a whole number from 1 to 100","max":100,"min":1,"name":"sides","optional":true,"type":"number"},)"
                     R"({"description":"a text","name":"note","optional":true,"rest":true,"type":"text"}],)"
                     R"("usage":"/roll [sides] [note]"}],"name":"roll"})"));

    // Only the forms that somebody may use.
    QCOMPARE(l_registry.describe("cm", l_nobody).value("forms").toArray().size(), 1);
    const QJsonArray l_forms = l_registry.describe("cm", [](const QString &f_permission) { return f_permission == "gm"; }).value("forms").toArray();
    QCOMPARE(l_forms.size(), 2);
    QCOMPARE(l_forms[1]["arguments"][0]["type"].toString(), QString("player"));
    QVERIFY(l_registry.describe("ban", l_nobody).isEmpty());
    QVERIFY(l_registry.describe("nosuch", l_nobody).isEmpty());
}

void tst_CommandRegistry::describesTheValuesOfLists()
{
    akashi::CommandService l_registry;
    QList<akashi::ArgumentValue> l_areas{{"0", "Lobby"}};
    QVERIFY(l_registry.addArgumentList("area", [&l_areas] { return l_areas; }, "plugin"));
    QVERIFY(!l_registry.addArgumentList("area", [] { return QList<akashi::ArgumentValue>(); }, "plugin"));
    const akashi::CommandSpec l_kick{
        .name = "area_kick",
        .arguments = {akashi::Argument::text("who").from("person").suggesting({"all"}), akashi::Argument::number("area").from("area")}};
    QVERIFY(l_registry.registerCommand(l_kick, [](akashi::CommandContext &) {}));

    const auto l_argument = [&l_registry](int f_index) {
        return l_registry.describe("area_kick", [](const QString &) { return false; }).value("forms")[0]["arguments"][f_index].toObject();
    };
    const auto l_strings = [](const QJsonValue &f_value) { return f_value.toVariant().toStringList(); };
    // Nobody added this one, so clients have to know it.
    QCOMPARE(l_argument(0)["list"].toString(), QString("person"));
    QCOMPARE(l_strings(l_argument(0)["choices"]), QStringList("all"));
    QVERIFY(!l_argument(0).contains("meanings"));
    QCOMPARE(l_argument(1)["type"].toString(), QString("number"));

    // Asked each time.
    l_areas.append(akashi::ArgumentValue{"1", "Courtroom"});
    QCOMPARE(l_strings(l_argument(1)["choices"]), QStringList({"0", "1"}));
    QCOMPARE(l_strings(l_argument(1)["meanings"]), QStringList({"Lobby", "Courtroom"}));

    l_registry.unregisterAll("plugin");
    QVERIFY(!l_argument(1).contains("choices"));
}

void tst_CommandRegistry::variantMatchPicksByArgCount()
{
    const akashi::CommandSpec l_spec = makeVariantSpec(QStringLiteral("listperms"));

    // First matching form in declaration order wins.
    QCOMPARE(l_spec.match(0)->id, QStringLiteral("own"));
    QCOMPARE(l_spec.match(1)->id, QStringLiteral("user"));
    QCOMPARE(l_spec.match(5)->id, QStringLiteral("user"));

    // Bounded windows reject counts outside them.
    const akashi::CommandSpec l_bounded{
        .variants = {
            {QStringLiteral("own"), 1, 1, {}, {}, {}, [](akashi::CommandContext &) {}},
            {QStringLiteral("user"), 2, 2, {}, {}, {}, [](akashi::CommandContext &) {}},
        },
    };
    QCOMPARE(l_bounded.match(0), nullptr);
    QCOMPARE(l_bounded.match(1)->id, QStringLiteral("own"));
    QCOMPARE(l_bounded.match(2)->id, QStringLiteral("user"));
    QCOMPARE(l_bounded.match(3), nullptr);
}

void tst_CommandRegistry::registerCommandValidatesVariants()
{
    akashi::CommandService l_registry;

    // The handlerless overload needs at least one variant.
    const akashi::CommandSpec l_empty{.name = QStringLiteral("empty")};
    QVERIFY(!l_registry.registerCommand(l_empty, QStringLiteral("core")));

    // Every variant needs an id and a handler.
    akashi::CommandSpec l_no_id = makeVariantSpec(QStringLiteral("noid"));
    l_no_id.variants[0].id.clear();
    QVERIFY(!l_registry.registerCommand(l_no_id, QStringLiteral("core")));

    akashi::CommandSpec l_no_handler = makeVariantSpec(QStringLiteral("nohandler"));
    l_no_handler.variants[1].handler = {};
    QVERIFY(!l_registry.registerCommand(l_no_handler, QStringLiteral("core")));

    QVERIFY(l_registry.registerCommand(makeVariantSpec(QStringLiteral("listperms")), QStringLiteral("core")));
    QCOMPARE(l_registry.spec("listperms")->variants.size(), 2);
}

void tst_CommandRegistry::registerVariantAppendsRestrictedForm()
{
    akashi::CommandService l_registry;
    const akashi::CommandSpec l_spec{
        .name = QStringLiteral("inspect"),
        .variants = {
            {QStringLiteral("own"), 0, 0, {}, {}, {}, [](akashi::CommandContext &) {}},
        },
    };
    QVERIFY(l_registry.registerCommand(l_spec, QStringLiteral("core")));

    // A plugin bolts a restricted one-argument form onto the command.
    akashi::CommandVariant l_extra{QStringLiteral("other"), 1, 1, {QStringLiteral("my.permission")}, {}, {}, [](akashi::CommandContext &) {}};
    QVERIFY(l_registry.registerVariant(QStringLiteral("inspect"), l_extra, QStringLiteral("my-plugin")));

    const auto l_stored = l_registry.spec("inspect");
    QCOMPARE(l_stored->variants.size(), 2);
    QCOMPARE(l_stored->match(1)->id, QStringLiteral("other"));
    QCOMPARE(l_stored->match(1)->permissions.names(), QStringList{QStringLiteral("my.permission")});
}

void tst_CommandRegistry::registerVariantRefusals()
{
    akashi::CommandService l_registry;
    QVERIFY(l_registry.registerCommand(makeVariantSpec(QStringLiteral("listperms")), QStringLiteral("core")));
    l_registry.registerCommand({QStringLiteral("plain"), {}, {}, 0, {}, {}}, [](akashi::CommandContext &) {});

    const auto l_handler = [](akashi::CommandContext &) {};

    // Unknown command.
    QVERIFY(!l_registry.registerVariant(QStringLiteral("missing"), {QStringLiteral("x"), 0, 0, {}, {}, {}, l_handler}));

    // A command without variants keeps its single handler reachable.
    QVERIFY(!l_registry.registerVariant(QStringLiteral("plain"), {QStringLiteral("x"), 0, 0, {}, {}, {}, l_handler}));

    // Duplicate id.
    QVERIFY(!l_registry.registerVariant(QStringLiteral("listperms"), {QStringLiteral("own"), 2, 2, {}, {}, {}, l_handler}));

    // The unbounded "user" form already covers two arguments.
    QVERIFY(!l_registry.registerVariant(QStringLiteral("listperms"), {QStringLiteral("two"), 2, 2, {}, {}, {}, l_handler}));

    QCOMPARE(l_registry.spec("listperms")->variants.size(), 2);
}

void tst_CommandRegistry::registerVariantRejectsMalformedForms()
{
    akashi::CommandService l_registry;
    QVERIFY(l_registry.registerCommand(makeVariantSpec(QStringLiteral("listperms")), QStringLiteral("core")));

    const auto l_handler = [](akashi::CommandContext &) {};

    // A form without an id or without a handler is refused.
    QVERIFY(!l_registry.registerVariant(QStringLiteral("listperms"), {QString(), 2, 2, {}, {}, {}, l_handler}));
    QVERIFY(!l_registry.registerVariant(QStringLiteral("listperms"), {QStringLiteral("mute"), 2, 2, {}, {}, {}, {}}));

    // An unbounded window swallows every count above it, so nothing can
    // sit beside the open-ended "user" form - not even far above it.
    QVERIFY(!l_registry.registerVariant(QStringLiteral("listperms"), {QStringLiteral("many"), 5, -1, {}, {}, {}, l_handler}));

    QCOMPARE(l_registry.spec("listperms")->variants.size(), 2);
}

void tst_CommandRegistry::unregisterAllSweepsAddedVariants()
{
    akashi::CommandService l_registry;
    const akashi::CommandSpec l_spec{
        .name = QStringLiteral("inspect"),
        .variants = {
            {QStringLiteral("own"), 0, 0, {}, {}, {}, [](akashi::CommandContext &) {}},
        },
    };
    QVERIFY(l_registry.registerCommand(l_spec, QStringLiteral("core")));
    QVERIFY(l_registry.registerVariant(QStringLiteral("inspect"),
                                       {QStringLiteral("other"), 1, 1, {}, {}, {}, [](akashi::CommandContext &) {}},
                                       QStringLiteral("my-plugin")));

    l_registry.unregisterAll(QStringLiteral("my-plugin"));

    // The command survives; only the plugin's form is gone.
    const auto l_stored = l_registry.spec("inspect");
    QVERIFY(l_stored.has_value());
    QCOMPARE(l_stored->variants.size(), 1);
    QCOMPARE(l_stored->variants.first().id, QStringLiteral("own"));
}

void tst_CommandRegistry::commandsHaveGroups()
{
    akashi::CommandRegistry l_registry;
    const auto l_nothing = [](akashi::CommandCall &) {};
    QVERIFY(l_registry.registerCommand({.name = "roll"}, l_nothing));
    QVERIFY(l_registry.registerCommand({.name = "coin"}, l_nothing));
    l_registry.groupNewCommands({.title = "Dice", .icon = "dice", .section = "Courtroom"});
    QVERIFY(l_registry.registerCommand({.name = "ban"}, l_nothing));
    l_registry.groupNewCommands({.title = "Bans"});
    QVERIFY(l_registry.registerCommand({.name = "add"}, l_nothing));
    QCOMPARE(l_registry.namesByGroup(), QStringList({"coin", "roll", "ban", "add"}));

    const auto l_nobody = [](const QString &) { return false; };
    const QJsonObject l_roll = l_registry.describe("roll", l_nobody);
    QCOMPARE(l_roll.value("group").toString(), QString("Dice"));
    QCOMPARE(l_roll.value("icon").toString(), QString("dice"));
    QCOMPARE(l_roll.value("section").toString(), QString("Courtroom"));
    QVERIFY(!l_registry.describe("add", l_nobody).contains("group"));
}

void tst_CommandRegistry::applyExtensionsOverridesVariantPermissions()
{
    akashi::CommandService l_registry;
    QVERIFY(l_registry.registerCommand(makeVariantSpec(QStringLiteral("listperms")), QStringLiteral("core")));

    QTemporaryDir l_dir;
    QVERIFY(l_dir.isValid());
    const QString l_path = l_dir.filePath(QStringLiteral("ext.json"));
    QFile l_file(l_path);
    QVERIFY(l_file.open(QIODevice::WriteOnly));
    l_file.write(R"({"listperms.user": {"permissions": "super"}, "listperms.missing": {"permissions": "super"}, "listperms": {"permissions": "super"}})");
    l_file.close();

    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("forms with their own permissions"));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("no variant"));
    l_registry.applyExtensions(l_path);

    const auto l_stored = l_registry.spec("listperms");
    // The addressed form changed; the base override on a variant command
    // only warns, and the other form keeps its permissions.
    QCOMPARE(l_stored->match(1)->permissions.names(), QStringList{QStringLiteral("super")});
    QVERIFY(l_stored->match(0)->permissions.isEmpty());
    QVERIFY(l_stored->permissions.isEmpty());
}

} // namespace unittests
} // namespace tests

QTEST_MAIN(tests::unittests::tst_CommandRegistry)
#include "tst_command_registry.moc"
