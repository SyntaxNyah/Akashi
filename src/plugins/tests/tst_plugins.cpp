// AI-generated: written by Claude.
#include "akashi/script_host.h"
#include "commands/command_registry.h"
#include "log/log.h"
#include "plugins/as_service.h"
#include "plugins/plugin_manager.h"
#include "plugins/service_registry.h"
#include "settings/config_store.h"

#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTest>

using namespace akashi;

// What a program with more to offer than the library does: its own context.
class ProgramContext : public PluginContext
{
  public:
    using PluginContext::PluginContext;
    static QStringList features() { return PluginContext::features() + QStringList{QStringLiteral("chat")}; }
    bool say(const QString &f_text)
    {
        if (!allows(QStringLiteral("chat"), QStringLiteral("say something"))) {
            return false;
        }
        said.append(f_text);
        return true;
    }

    QStringList said;
};

class TestCall : public CommandCall
{
  public:
    using CommandCall::CommandCall;
    void reply(const QString &f_message) override { replies.append(f_message); }
    bool canPerform(const QString &) const override { return true; }

    QStringList replies;
};

// Runs a function of the test in place of each script.
class TestHost : public ScriptHost
{
  public:
    QString runtime() const override { return QStringLiteral("test"); }
    QList<PluginInfo> findPlugins(const QString &) override { return found; }
    bool startPlugin(PluginContext &f_context, const QString &) override
    {
        started.append(f_context.pluginId());
        return !start || start(f_context);
    }
    void stopPlugin(const QString &f_plugin_id) override { stopped.append(f_plugin_id); }

    void add(const QString &f_id, const QStringList &f_uses = {}, const QStringList &f_needs = {})
    {
        PluginInfo l_info;
        l_info.id = f_id;
        l_info.runtime = runtime();
        l_info.uses = f_uses;
        l_info.needs = f_needs;
        found.append(l_info);
    }

    QList<PluginInfo> found;
    std::function<bool(PluginContext &)> start;
    QStringList started;
    QStringList stopped;
};

// A program with plugins, put together from the libraries alone.
struct Program
{
    Program()
    {
        services.registerService(commands);
        services.registerService(config);
        services.registerService(log);
        PluginSetup l_setup;
        l_setup.features = ProgramContext::features();
        l_setup.reserved_ids = QStringList{QStringLiteral("program")};
        l_setup.make_context = [this](ServiceRegistry *f_services, const PluginInfo &f_info) -> std::unique_ptr<PluginContext> {
            return std::make_unique<ProgramContext>(f_services, f_info, dir.filePath(QStringLiteral("mods")));
        };
        manager = std::make_unique<PluginManager>(&services, dir.path(), l_setup);
        manager->scriptHosts().addHost(host, QStringLiteral("test"));
    }

    PluginInfo info(const QString &f_id) const { return *manager->pluginInfo(f_id); }

    QTemporaryDir dir;
    ServiceRegistry services;
    std::shared_ptr<AsService<CommandRegistry>> commands = std::make_shared<AsService<CommandRegistry>>(QStringLiteral("akashi.commands"));
    std::shared_ptr<AsService<ConfigStore>> config = std::make_shared<AsService<ConfigStore>>(QStringLiteral("akashi.config"), dir.filePath(QStringLiteral("config")));
    std::shared_ptr<AsService<Log>> log = std::make_shared<AsService<Log>>(QStringLiteral("akashi.log"), 10);
    std::shared_ptr<TestHost> host = std::make_shared<TestHost>();
    std::unique_ptr<PluginManager> manager;
};

class tst_Plugins : public QObject
{
    Q_OBJECT

  private Q_SLOTS:
    void aPluginUsesWhatEveryProgramHas();
    void programsAddTheirOwn();
    void programsDecideWhatIsAllowed();
    void everythingLeavesWithThePlugin();
    void needsDecideTheOrder();
    void workWithoutAnySetup();
};

void tst_Plugins::aPluginUsesWhatEveryProgramHas()
{
    Program l_program;
    l_program.host->add(QStringLiteral("dice"), {QStringLiteral("commands"), QStringLiteral("log")});
    l_program.host->start = [](PluginContext &f_context) {
        CommandSpec l_spec;
        l_spec.name = QStringLiteral("dice");
        l_spec.arguments = {Argument::number(QStringLiteral("sides")).defaultsTo(6)};
        return f_context.declareSettings({ConfigEntry(QStringLiteral("loud"), true, QStringLiteral("Shout."))}) &&
               f_context.setting<bool>(QStringLiteral("loud")) &&
               f_context.setSetting(QStringLiteral("loud"), false) &&
               f_context.writeFile(QStringLiteral("rolls.txt"), "4") &&
               f_context.addLogTemplate(QStringLiteral("dice"), QStringLiteral("rolled {message}")) &&
               f_context.log(LogEntry{.type = QStringLiteral("dice"), .group = QStringLiteral("table"), .values = {{QStringLiteral("message"), QStringLiteral("4")}}}) &&
               f_context.addCommand(l_spec, [](CommandCall &f_call) { f_call.reply(QString::number(f_call.number(QStringLiteral("sides")))); });
    };
    l_program.manager->startPlugins();
    QCOMPARE(l_program.info(QStringLiteral("dice")).error, QString());
    QVERIFY(l_program.info(QStringLiteral("dice")).state == PluginInfo::State::Started);

    TestCall l_call(QStringLiteral("dice"), {QStringLiteral("20")});
    l_program.commands->run(l_call);
    QCOMPARE(l_call.replies, QStringList{QStringLiteral("20")});
    QVERIFY(QFile::exists(l_program.dir.filePath(QStringLiteral("mods/dice/rolls.txt"))));
    QVERIFY(QFile::exists(l_program.config->filePath(QStringLiteral("plugins/dice.json"))));
    QCOMPARE(l_program.log->recent(QStringLiteral("table"), 5).size(), 1);
}

void tst_Plugins::programsAddTheirOwn()
{
    Program l_program;
    l_program.host->add(QStringLiteral("greeter"), {QStringLiteral("chat")});
    l_program.host->add(QStringLiteral("quiet"));
    QStringList l_said;
    l_program.host->start = [&l_said](PluginContext &f_context) {
        auto &l_context = static_cast<ProgramContext &>(f_context);
        if (l_context.say(QStringLiteral("hello"))) {
            l_said.append(f_context.pluginId());
        }
        return true;
    };
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Refused plugin quiet to say something: add \"chat\""));
    l_program.manager->startPlugins();
    QCOMPARE(l_said, QStringList{QStringLiteral("greeter")});
}

void tst_Plugins::programsDecideWhatIsAllowed()
{
    Program l_program;
    l_program.host->add(QStringLiteral("program"));
    l_program.host->add(QStringLiteral("admin"), {QStringLiteral("moderation")});
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("admin is not running"));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("program is not running"));
    l_program.manager->startPlugins();
    QVERIFY(l_program.info(QStringLiteral("program")).error.contains(QStringLiteral("the program uses itself")));
    QVERIFY(l_program.info(QStringLiteral("admin")).error.contains(QStringLiteral("Known are commands, log, chat")));
}

void tst_Plugins::everythingLeavesWithThePlugin()
{
    Program l_program;
    l_program.host->add(QStringLiteral("dice"), {QStringLiteral("commands"), QStringLiteral("log")});
    l_program.host->start = [](PluginContext &f_context) {
        CommandSpec l_spec;
        l_spec.name = QStringLiteral("dice");
        return f_context.addCommand(l_spec, [](CommandCall &) {}) && f_context.addLogTemplate(QStringLiteral("dice"), QStringLiteral("x"));
    };
    l_program.manager->startPlugins();
    QVERIFY(l_program.commands->contains(QStringLiteral("dice")));
    QVERIFY(l_program.log->hasTemplate(QStringLiteral("dice")));

    QVERIFY(l_program.manager->unloadPlugin(QStringLiteral("dice")));
    QVERIFY(!l_program.commands->contains(QStringLiteral("dice")));
    QVERIFY(!l_program.log->hasTemplate(QStringLiteral("dice")));
    QCOMPARE(l_program.host->stopped, QStringList{QStringLiteral("dice")});
}

void tst_Plugins::needsDecideTheOrder()
{
    Program l_program;
    l_program.host->add(QStringLiteral("a"), {}, {QStringLiteral("b")});
    l_program.host->add(QStringLiteral("b"));
    l_program.host->add(QStringLiteral("c"), {}, {QStringLiteral("missing")});
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("c is not running: it needs missing"));
    l_program.manager->startPlugins();
    QCOMPARE(l_program.host->started, QStringList({QStringLiteral("b"), QStringLiteral("a")}));
    QVERIFY(!l_program.manager->unloadPlugin(QStringLiteral("b")));
    QVERIFY(l_program.manager->unloadPlugin(QStringLiteral("b"), true));
    QCOMPARE(l_program.host->stopped, QStringList({QStringLiteral("a"), QStringLiteral("b")}));
}

// The smallest program: no setup, no services.
void tst_Plugins::workWithoutAnySetup()
{
    QTemporaryDir l_dir;
    ServiceRegistry l_services;
    PluginManager l_manager(&l_services, l_dir.path());
    auto l_host = std::make_shared<TestHost>();
    l_host->add(QStringLiteral("lonely"), {QStringLiteral("commands")});
    bool l_added = true;
    l_host->start = [&l_added](PluginContext &f_context) {
        CommandSpec l_spec;
        l_spec.name = QStringLiteral("dice");
        l_added = f_context.addCommand(l_spec, [](CommandCall &) {});
        return true;
    };
    l_manager.scriptHosts().addHost(l_host, QStringLiteral("test"));
    l_manager.startPlugins();
    QCOMPARE(l_host->started, QStringList{QStringLiteral("lonely")});
    QVERIFY(!l_added);
}

QTEST_GUILESS_MAIN(tst_Plugins)
#include "tst_plugins.moc"
