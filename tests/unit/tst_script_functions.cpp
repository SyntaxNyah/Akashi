// AI-generated: written by Claude.
#include "akashi/sanctions.h"
#include "akashi/script_functions.h"
#include "akashi/server_plugin_context.h"
#include "akashi/server_script_functions.h"
#include "core/authenticator_registry.h"
#include "core/client_identity.h"
#include "core/client_session.h"
#include "core/command_service.h"
#include "core/exit_code.h"
#include "core/permission_registry.h"
#include "core/player_directory.h"
#include "core/server.h"
#include "core/text_filter_registry.h"
#include "plugins/service_registry.h"
#include "testtools/fake_connection.h"
#include "world/area.h"
#include "world/rule_registry.h"
#include "world/world.h"

#include <QCoreApplication>
#include <QDir>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTest>

#include <vector>

namespace tests {
namespace unittests {

using namespace akashi;

// A C string as the pointer and length the functions take.
#define TEXT_ARG(f_text) f_text, strlen(f_text)

static QByteArray take(const char *f_text, size_t f_length)
{
    return QByteArray(f_text, qsizetype(f_length));
}

// The C functions against a whole server that only does not listen.
class tst_ScriptFunctions : public QObject
{
    Q_OBJECT

  private Q_SLOTS:
    void initTestCase();
    void cleanupTestCase();
    void init();
    void cleanup();

    void commandGetsItsContextAndArguments();
    void filterCanChangeAndDrop();
    void rulesAndHooksJoinActions();
    void eventsCarryWhereTheyHappened();
    void settingsFallBackAndConvert();
    void databaseRoundTrip();
    void failedMigrationIsUndone();
    void builtInSanctionNeedsTheInvokersPermission();
    void ownSanctionIsUpToTheScript();
    void movingSomebodyNeedsTheInvokersPermission();
    void missingUsesMakesCallsFail();

  private:
    AkashiPlugin *plugin() { return scriptHandle(*m_context); }
    AkashiCommandContext *command() { return scriptHandle(*m_command); }
    CommandService &commands() { return *m_server->services()->resolve<CommandService>(QStringLiteral("akashi.commands")); }
    ClientSession *join();
    // A command somebody runs with their own or the other one's id.
    void runAs(ClientSession *f_invoker, ClientSession *f_target);

    QTemporaryDir m_dir;
    QString m_old_dir;
    std::unique_ptr<Server> m_server;
    const CharacterList m_characters;
    std::unique_ptr<ServerPluginContext> m_context;
    std::unique_ptr<CommandContext> m_command;
    ClientSession *m_invoker = nullptr;
    ClientSession *m_target = nullptr;
};

void tst_ScriptFunctions::initTestCase()
{
    const QDir l_source(QStringLiteral(SERVER_CONFIG_DIR));
    QVERIFY(QDir().mkpath(m_dir.filePath(QStringLiteral("config/text"))));
    const QStringList l_folders{QString(), QStringLiteral("text/")};
    for (const QString &l_folder : l_folders) {
        const QStringList l_files = QDir(l_source.filePath(l_folder)).entryList(QDir::Files);
        for (const QString &l_file : l_files) {
            QVERIFY(QFile::copy(l_source.filePath(l_folder + l_file), m_dir.filePath(QStringLiteral("config/") + l_folder + l_file)));
        }
    }
    m_old_dir = QDir::currentPath();
    QVERIFY(QDir::setCurrent(m_dir.path()));

    m_server = std::make_unique<Server>();
    QVERIFY(m_server->start() == ExitCode::Ok);
    m_invoker = join();
    m_target = join();
}

void tst_ScriptFunctions::cleanupTestCase()
{
    m_command.reset();
    m_context.reset();
    m_server.reset();
    QDir::setCurrent(m_old_dir);
}

ClientSession *tst_ScriptFunctions::join()
{
    const auto l_players = m_server->services()->resolve<PlayerDirectory>(QStringLiteral("akashi.players"));
    const int l_id = l_players->takeId();
    const auto l_world = m_server->services()->resolve<World>(QStringLiteral("akashi.world"));
    const auto l_permissions = m_server->services()->resolve<PermissionRegistry>(QStringLiteral("akashi.permissions"));
    const auto l_logins = m_server->services()->resolve<AuthenticatorRegistry>(QStringLiteral("akashi.auth"));
    auto *l_client = new ClientSession({.identity = {.world = l_world.get(), .characters = &m_characters, .permissions = l_permissions.get(), .authenticators = l_logins.get(), .settings = &m_server->settings()}}, new FakeConnection, l_id);
    l_client->person().ipid = "ipid of " + l_client->person().address.toString();
    l_players->addClient(&l_client->person());
    return l_client;
}

void tst_ScriptFunctions::runAs(ClientSession *f_invoker, ClientSession *f_target)
{
    m_command = std::make_unique<CommandContext>(commands().contextFor(f_invoker->identity(), QStringLiteral("test"), {QString::number(f_target->identity().id())}));
}

void tst_ScriptFunctions::init()
{
    PluginInfo l_info;
    l_info.id = QStringLiteral("test.script");
    l_info.uses = {QStringLiteral("actions"), QStringLiteral("commands"), QStringLiteral("events"), QStringLiteral("rules"), QStringLiteral("text-filters")};
    m_context = std::make_unique<ServerPluginContext>(m_server->services(), l_info);
    m_invoker->person().setAuthenticated(false);
    runAs(m_invoker, m_target);
}

void tst_ScriptFunctions::cleanup()
{
    m_server->services()->unregisterEverythingOf(QStringLiteral("test.script"));
}

void tst_ScriptFunctions::commandGetsItsContextAndArguments()
{
    struct Seen
    {
        int identity_id = -1;
        QStringList arguments;
    } l_seen;
    const auto l_handler = [](void *f_data, AkashiCommandContext *f_context, int f_count, const char *const *f_arguments) {
        auto *l_out = static_cast<Seen *>(f_data);
        l_out->identity_id = akashi_client_identity_id(f_context);
        for (int i = 0; i < f_count; i++) {
            l_out->arguments.append(QString::fromUtf8(f_arguments[i]));
        }
    };
    QVERIFY(akashi_register_command(plugin(), TEXT_ARG("testdice"), TEXT_ARG("/testdice"), TEXT_ARG("Rolls."), l_handler, &l_seen, TEXT_ARG(""), 0));
    // The name is taken now.
    QVERIFY(!akashi_register_command(plugin(), TEXT_ARG("testdice"), TEXT_ARG("/testdice"), TEXT_ARG("Rolls."), l_handler, &l_seen, TEXT_ARG(""), 0));

    const QStringList l_arguments{QStringLiteral("ü"), QStringLiteral("2")};
    CommandContext l_context = commands().contextFor(m_invoker->identity(), QStringLiteral("testdice"), l_arguments);
    commands().handler(QStringLiteral("testdice"))(l_context);
    QCOMPARE(l_seen.identity_id, m_invoker->identity().id());
    QCOMPARE(l_seen.arguments, l_arguments);
}

void tst_ScriptFunctions::filterCanChangeAndDrop()
{
    const auto l_filter = [](void *, const char *f_text, size_t f_length, AkashiFilterResult *f_result) {
        const QByteArray l_text = take(f_text, f_length);
        if (l_text == "drop") {
            return 0;
        }
        if (l_text == "change") {
            akashi_filter_set_text(f_result, TEXT_ARG("changed"));
        }
        return 1;
    };
    QVERIFY(akashi_register_text_filter(plugin(), TEXT_ARG("test"), 1, 1, l_filter, nullptr));
    const auto l_filters = m_server->services()->resolve<TextFilterRegistry>(QStringLiteral("akashi.textfilters"));
    QCOMPARE(l_filters->apply(QStringLiteral("change"), {}), QStringLiteral("changed"));
    QCOMPARE(l_filters->apply(QStringLiteral("keep"), {}), QStringLiteral("keep"));
    QVERIFY(!l_filters->apply(QStringLiteral("drop"), {}));
}

void tst_ScriptFunctions::rulesAndHooksJoinActions()
{
    // Refuses the word of the rule, or "pear" when it is no rule.
    const auto l_check = [](void *, int f_count, const char *const *f_keys, const char *const *f_values,
                            int f_settings_count, const char *const *f_settings_keys, const char *const *f_settings, AkashiActionResult *f_result) {
        const char *l_word = f_settings_keys && f_settings_count == 1 ? f_settings[0] : "pear";
        for (int i = 0; i < f_count; i++) {
            if (qstrcmp(f_keys[i], "document") == 0 && qstrcmp(f_values[i], l_word) == 0) {
                akashi_action_refuse(f_result, TEXT_ARG(""));
            }
        }
    };
    const auto l_change = [](void *, int, const char *const *, const char *const *, int, const char *const *, const char *const *, AkashiActionResult *f_result) {
        const char *const l_keys[] = {"document"};
        const char *const l_values[] = {"changed"};
        akashi_action_set_values(f_result, 1, l_keys, l_values);
    };
    QVERIFY(!akashi_register_rule(plugin(), TEXT_ARG("no_word"), TEXT_ARG("during"), l_check, nullptr));
    QVERIFY(akashi_register_rule(plugin(), TEXT_ARG("no_word"), TEXT_ARG("check"), l_check, nullptr));

    const auto l_rules = m_server->services()->resolve<RuleRegistry>(QStringLiteral("akashi.rules"));
    const RuleFunction l_rule = l_rules->build(QStringLiteral("no_word"), {{QStringLiteral("word"), QStringLiteral("banana")}});
    const auto l_ask = [&l_rule](const QString &f_text) {
        ActionInfo l_info;
        l_info.values = {{QStringLiteral("document"), f_text}};
        return std::get<ActionCheck>(l_rule)(l_info);
    };
    QCOMPARE(l_ask(QStringLiteral("pear")), Refusal());
    QCOMPARE(l_ask(QStringLiteral("banana")), Refusal(QStringLiteral("This is not allowed here.")));

    const auto l_write = [this](const char *f_text) {
        const char *const l_keys[] = {"document"};
        const char *const l_values[] = {f_text};
        size_t l_length = 0;
        const char *l_answer = akashi_perform_action(plugin(), TEXT_ARG("change_document"), 0, 1, l_keys, l_values, &l_length);
        return take(l_answer, l_length);
    };
    QVERIFY(!akashi_register_action_hook(plugin(), TEXT_ARG("dance"), TEXT_ARG("check"), l_check, nullptr, 0));
    QVERIFY(!akashi_register_action_hook(plugin(), TEXT_ARG("change_document"), TEXT_ARG("during"), l_check, nullptr, 0));
    QVERIFY(akashi_register_action_hook(plugin(), TEXT_ARG("change_document"), TEXT_ARG("check"), l_check, nullptr, 0));
    QCOMPARE(l_write("pear"), QByteArray("This is not allowed here."));
    QCOMPARE(l_write("apple"), QByteArray());
    const auto l_world = m_server->services()->resolve<World>(QStringLiteral("akashi.world"));
    QCOMPARE(l_world->areaById(0)->document(), QStringLiteral("apple"));
    QVERIFY(akashi_register_action_hook(plugin(), TEXT_ARG("change_document"), TEXT_ARG("change"), l_change, nullptr, 0));
    QCOMPARE(l_write("pear"), QByteArray());
    QCOMPARE(l_world->areaById(0)->document(), QStringLiteral("changed"));
}

void tst_ScriptFunctions::eventsCarryWhereTheyHappened()
{
    QVariantMap l_seen;
    const auto l_handler = [](void *f_data, int f_count, const char *const *f_keys, const char *const *f_values) {
        for (int i = 0; i < f_count; i++) {
            static_cast<QVariantMap *>(f_data)->insert(QString::fromUtf8(f_keys[i]), QString::fromUtf8(f_values[i]));
        }
    };
    QVERIFY(akashi_subscribe_event(plugin(), TEXT_ARG("rolled"), l_handler, &l_seen));
    const char *const l_keys[] = {"sides", "area_id"};
    const char *const l_values[] = {"6", "from the event"};
    QVERIFY(akashi_publish_event(plugin(), TEXT_ARG("rolled"), 2, l_keys, l_values, 0));
    QCOMPARE(l_seen.value(QStringLiteral("sides")).toString(), QStringLiteral("6"));
    QCOMPARE(l_seen.value(QStringLiteral("area_id")).toString(), QStringLiteral("from the event"));
    QVERIFY(l_seen.contains(QStringLiteral("client_identity_id")));
}

void tst_ScriptFunctions::settingsFallBackAndConvert()
{
    const auto l_sides = [this] {
        size_t l_length = 0;
        const char *l_text = akashi_config_get(plugin(), TEXT_ARG("sides"), TEXT_ARG("4"), &l_length);
        return take(l_text, l_length);
    };
    QCOMPARE(l_sides(), QByteArray("4"));
    QVERIFY(akashi_config_declare(plugin(), TEXT_ARG("sides"), TEXT_ARG("int"), TEXT_ARG("6"), TEXT_ARG("")));
    QCOMPARE(l_sides(), QByteArray("6"));
    QVERIFY(akashi_config_set(plugin(), TEXT_ARG("sides"), TEXT_ARG("20")));
    QCOMPARE(l_sides(), QByteArray("20"));
}

static void collectRow(void *f_data, int f_count, const char *const *f_columns, const char *const *f_values)
{
    for (int i = 0; i < f_count; i++) {
        static_cast<QStringList *>(f_data)->append(QString::fromUtf8(f_columns[i]) + QLatin1Char('=') + QString::fromUtf8(f_values[i]));
    }
}

void tst_ScriptFunctions::databaseRoundTrip()
{
    QVERIFY(akashi_sql_exec(plugin(), TEXT_ARG("CREATE TABLE rolls(name TEXT, side INTEGER)"), 0, nullptr, nullptr) >= 0);
    const char *const l_values[] = {"Phoenix", "6"};
    const size_t l_lengths[] = {7, 1};
    QCOMPARE(akashi_sql_exec(plugin(), TEXT_ARG("INSERT INTO rolls VALUES(?, ?)"), 2, l_values, l_lengths), 1);
    QStringList l_rows;
    QCOMPARE(akashi_sql_query(plugin(), TEXT_ARG("SELECT * FROM rolls WHERE name = ?"), collectRow, &l_rows, 1, l_values, l_lengths), 1);
    QCOMPARE(l_rows, QStringList({QStringLiteral("name=Phoenix"), QStringLiteral("side=6")}));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("SQL of test.script failed"));
    QCOMPARE(akashi_sql_query(plugin(), TEXT_ARG("SELECT nonsense"), collectRow, &l_rows, 0, nullptr, nullptr), -1);
}

void tst_ScriptFunctions::failedMigrationIsUndone()
{
    const auto l_failing = [](void *f_data) {
        akashi_sql_exec(static_cast<AkashiPlugin *>(f_data), TEXT_ARG("CREATE TABLE notes(id INTEGER)"), 0, nullptr, nullptr);
        return 0;
    };
    const auto l_working = [](void *f_data) {
        return int(akashi_sql_exec(static_cast<AkashiPlugin *>(f_data), TEXT_ARG("CREATE TABLE notes(id INTEGER)"), 0, nullptr, nullptr) >= 0);
    };
    QVERIFY(!akashi_sql_migrate(plugin(), 1, l_failing, plugin()));
    // Works only when the table of the first try is gone again.
    QVERIFY(akashi_sql_migrate(plugin(), 1, l_working, plugin()));
    // Up to date, so this does not run.
    QVERIFY(akashi_sql_migrate(plugin(), 1, l_failing, plugin()));
}

void tst_ScriptFunctions::builtInSanctionNeedsTheInvokersPermission()
{
    QVERIFY(!akashi_target_set_sanction(command(), 0, TEXT_ARG("muted"), 1));
    QVERIFY(!m_target->person().hasSanction(sanction::muted));

    m_invoker->person().setAuthenticated(true);
    QVERIFY(akashi_target_set_sanction(command(), 0, TEXT_ARG("muted"), 1));
    QVERIFY(akashi_target_has_sanction(command(), 0, TEXT_ARG("muted")));

    // Lifting it takes the same permission.
    m_invoker->person().setAuthenticated(false);
    QVERIFY(!akashi_target_set_sanction(command(), 0, TEXT_ARG("muted"), 0));
    QVERIFY(m_target->person().hasSanction(sanction::muted));
    m_target->person().setSanction(sanction::muted, false);
}

void tst_ScriptFunctions::ownSanctionIsUpToTheScript()
{
    QVERIFY(akashi_target_set_sanction(command(), 0, TEXT_ARG("sparkle"), 1));
    QVERIFY(m_target->person().hasSanction(QStringLiteral("sparkle")));
    QVERIFY(akashi_target_set_sanction(command(), 0, TEXT_ARG("sparkle"), 0));
}

void tst_ScriptFunctions::movingSomebodyNeedsTheInvokersPermission()
{
    QVERIFY(m_server->services()->resolve<World>(QStringLiteral("akashi.world"))->areaCount() > 1);
    QVERIFY(!akashi_target_change_area(command(), 0, 1));
    QCOMPARE(m_target->identity().areaId(), 0);

    // Moving oneself takes nothing.
    runAs(m_invoker, m_invoker);
    QVERIFY(akashi_target_change_area(command(), 0, 1));
    QCOMPARE(m_invoker->identity().areaId(), 1);
    QVERIFY(!akashi_target_change_area(command(), 0, 9999));
    QVERIFY(akashi_target_change_area(command(), 0, 0));
}

void tst_ScriptFunctions::missingUsesMakesCallsFail()
{
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("add \"console\""));
    QVERIFY(!akashi_register_console_action(plugin(), TEXT_ARG("Roll"), [](void *) {}, nullptr));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("add \"world\""));
    QCOMPARE(akashi_world_area_count(plugin()), 0);
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("add \"all-databases\""));
    QCOMPARE(akashi_sql_read(plugin(), TEXT_ARG("main"), TEXT_ARG("SELECT 1"), nullptr, nullptr, 0, nullptr, nullptr), -1);
}

} // namespace unittests
} // namespace tests

int main(int argc, char *argv[])
{
    // With this argument the server does not open a port.
    char l_check_config[] = "--check-config";
    std::vector<char *> l_arguments(argv, argv + argc);
    l_arguments.push_back(l_check_config);
    l_arguments.push_back(nullptr);
    int l_count = argc + 1;
    QCoreApplication l_app(l_count, l_arguments.data());
    tests::unittests::tst_ScriptFunctions l_test;
    return QTest::qExec(&l_test, argc, argv);
}

#include "tst_script_functions.moc"
