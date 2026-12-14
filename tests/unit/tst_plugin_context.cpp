// AI-generated: written by Claude.
#include "akashi/server_plugin.h"
#include "core/actions.h"
#include "core/actions/music_actions.h"
#include "core/command_service.h"
#include "core/config_service.h"
#include "core/events.h"
#include "core/log_service.h"
#include "core/permission_registry.h"
#include "core/player_directory.h"
#include "core/scheduler.h"
#include "core/text_filter_registry.h"
#include "plugins/service_registry.h"
#include "world/area.h"
#include "world/rule_registry.h"
#include "world/world.h"

#include <QDir>
#include <QRegularExpression>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>

namespace tests {
namespace unittests {

using namespace akashi;

class MinimalPlugin : public QObject, public ServerPlugin
{
    Q_OBJECT
    Q_INTERFACES(akashi::ServerPlugin)

  public:
    bool start(ServerPluginContext &) override { return true; }
};

class NamedService : public Service
{
  public:
    QString serviceId() const override { return QStringLiteral("test.dice"); }
    ServiceVersion serviceVersion() const override { return {1, 0, 0}; }
};

// The server parts a plugin can reach, without a server.
struct ContextRig
{
    explicit ContextRig(const QStringList &f_uses)
    {
        info.id = QStringLiteral("test.plugin");
        info.uses = f_uses;
        services.registerService(commands);
        services.registerService(filters);
        services.registerService(rules);
        services.registerService(permissions);
        services.registerService(log);
        services.registerService(config);
        services.registerService(scheduler);
    }

    std::unique_ptr<ServerPluginContext> context() { return std::make_unique<ServerPluginContext>(&services, info); }

    QTemporaryDir dir;
    PluginInfo info;
    ServiceRegistry services;
    std::shared_ptr<CommandService> commands = std::make_shared<CommandService>();
    std::shared_ptr<TextFilterRegistry> filters = std::make_shared<TextFilterRegistry>();
    std::shared_ptr<RuleRegistry> rules = std::make_shared<RuleRegistry>();
    std::shared_ptr<PermissionRegistry> permissions = std::make_shared<PermissionRegistry>();
    std::shared_ptr<LogService> log = std::make_shared<LogService>(nullptr, 10);
    std::shared_ptr<ConfigService> config = std::make_shared<ConfigService>(dir.path());
    std::shared_ptr<Scheduler> scheduler = std::make_shared<Scheduler>();
};

static CommandSpec makeCommand()
{
    CommandSpec l_spec;
    l_spec.name = QStringLiteral("dice");
    return l_spec;
}

class tst_PluginContext : public QObject
{
    Q_OBJECT

  private Q_SLOTS:
    void initTestCase();
    void cleanupTestCase();

    void interfaceCarriesTheSdkVersion();
    void nothingWorksWithoutUses();
    void usesOpensExactlyItsGroup();
    void everythingLeavesWithThePlugin();
    void settingsKeepTheirType();
    void filesStayInTheFolder();
    void servicesNeedToBeDeclared();
    void grantsHaveTheirLimits();
    void jobsOfTwoPluginsCanShareAName();
    void logTemplatesOfTheServerStay();
    void actionsCanBeJoinedAndStarted();

  private:
    QTemporaryDir m_dir;
    QString m_old_dir;
};

void tst_PluginContext::initTestCase()
{
    // Plugin data goes to data/ in the working directory.
    m_old_dir = QDir::currentPath();
    QVERIFY(QDir::setCurrent(m_dir.path()));
}

void tst_PluginContext::cleanupTestCase()
{
    QDir::setCurrent(m_old_dir);
}

void tst_PluginContext::interfaceCarriesTheSdkVersion()
{
    MinimalPlugin l_plugin;
    QVERIFY(qobject_cast<ServerPlugin *>(static_cast<QObject *>(&l_plugin)));
    QCOMPARE(QString::fromLatin1(AkashiServerPlugin_iid), QStringLiteral("org.akashi.ServerPlugin/") + QStringLiteral(AKASHI_SDK_VERSION));
}

void tst_PluginContext::nothingWorksWithoutUses()
{
    ContextRig l_rig({});
    const auto l_context = l_rig.context();
    const auto l_expect_refusal = [](const char *f_feature) {
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("Refused plugin test.plugin.*add \"%1\"").arg(QLatin1String(f_feature))));
    };

    l_expect_refusal("commands");
    QVERIFY(!l_context->addCommand(makeCommand(), [](CommandContext &) {}));
    QVERIFY(!l_rig.commands->contains(QStringLiteral("dice")));
    l_expect_refusal("text-filters");
    QVERIFY(!l_context->addTextFilter(QStringLiteral("loud"), 1, TextFilterFn([](const QString &f_text) { return f_text; }), true));
    l_expect_refusal("events");
    QVERIFY(!l_context->addObserver(QStringLiteral("ban_issued"), 0, [](const ActionInfo &) {}));
    l_expect_refusal("rules");
    QVERIFY(!l_context->addCheckRule(QStringLiteral("no"), [](const QVariantMap &) { return ActionCheck(); }));
    l_expect_refusal("permissions");
    QVERIFY(!l_context->addPermission({QStringLiteral("dice.roll"), QStringLiteral("Roll"), QStringLiteral("fun")}));
    l_expect_refusal("scheduler");
    QVERIFY(!l_context->addJob(QStringLiteral("nightly"), Schedule::daily(QTime(3, 0)), [] {}));
    l_expect_refusal("log");
    QVERIFY(!l_context->log({}));
    l_expect_refusal("players");
    QVERIFY(l_context->players().isEmpty());
    l_expect_refusal("moderation");
    QVERIFY(!l_context->moderation());
    l_expect_refusal("network");
    QVERIFY(!l_context->networkManager());
    l_expect_refusal("all-databases");
    QVERIFY(!l_context->readDatabase(QStringLiteral("main")).isOpen());
    l_expect_refusal("internals");
    QVERIFY(!l_context->internals());
}

void tst_PluginContext::usesOpensExactlyItsGroup()
{
    ContextRig l_rig({QStringLiteral("commands")});
    const auto l_context = l_rig.context();
    QVERIFY(l_context->addCommand(makeCommand(), [](CommandContext &) {}));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("add \"internals\""));
    QVERIFY(!l_context->internals());
}

void tst_PluginContext::everythingLeavesWithThePlugin()
{
    ContextRig l_rig({QStringLiteral("commands"), QStringLiteral("events"), QStringLiteral("rules"), QStringLiteral("scheduler"), QStringLiteral("text-filters")});
    const auto l_context = l_rig.context();
    QSettings l_areas_ini(m_dir.filePath("blank_areas.ini"), QSettings::IniFormat);
    const World l_world(l_rig.rules.get(), &l_areas_ini);
    l_rig.services.registerService(std::make_shared<Events>(l_world));
    int l_events = 0;
    QVERIFY(l_context->addCommand(makeCommand(), [](CommandContext &) {}));
    QVERIFY(l_context->addTextFilter(QStringLiteral("loud"), 1, TextFilterFn([](const QString &f_text) { return f_text.toUpper(); }), true));
    QVERIFY(l_context->addObserver(QStringLiteral("rolled"), 0, [&l_events](const ActionInfo &) { l_events++; }));
    QVERIFY(l_context->addJob(QStringLiteral("nightly"), Schedule::daily(QTime(3, 0)), [] {}));
    QVERIFY(l_context->addDoneRule(QStringLiteral("cheer"), [](const QVariantMap &) { return ActionDone([](const ActionInfo &) {}); }));
    QVERIFY(l_rig.rules->knows(QStringLiteral("cheer")));
    QVERIFY(l_context->publishEvent(QStringLiteral("rolled"), {}));
    QCOMPARE(l_events, 1);

    l_rig.services.unregisterEverythingOf(QStringLiteral("test.plugin"));
    QVERIFY(!l_rig.commands->contains(QStringLiteral("dice")));
    QVERIFY(!l_rig.filters->hasFilter(QStringLiteral("loud")));
    QVERIFY(!l_rig.rules->knows(QStringLiteral("cheer")));
    QVERIFY(!l_context->nextRunAt(QStringLiteral("nightly")));
    QVERIFY(l_context->publishEvent(QStringLiteral("rolled"), {}));
    QCOMPARE(l_events, 1);
}

void tst_PluginContext::settingsKeepTheirType()
{
    ContextRig l_rig({});
    const auto l_context = l_rig.context();
    QVERIFY(!l_context->setting(QStringLiteral("sides")).isValid());
    QVERIFY(l_context->declareSettings({ConfigEntry(QStringLiteral("sides"), 6, QStringLiteral("Sides."))}));
    // A second call adds, it does not replace.
    QVERIFY(l_context->declareSettings({ConfigEntry(QStringLiteral("loud"), false, QStringLiteral("Loud."))}));
    QCOMPARE(l_context->setting<int>(QStringLiteral("sides")), 6);

    QVERIFY(l_context->setSetting(QStringLiteral("sides"), QStringLiteral("20")));
    QCOMPARE(l_context->setting(QStringLiteral("sides")).typeId(), int(QMetaType::Int));
    QCOMPARE(l_context->setting<int>(QStringLiteral("sides")), 20);
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("holds another type"));
    QVERIFY(!l_context->setSetting(QStringLiteral("sides"), QStringLiteral("many")));
    QCOMPARE(l_context->setting<int>(QStringLiteral("sides")), 20);
}

void tst_PluginContext::filesStayInTheFolder()
{
    ContextRig l_rig({});
    const auto l_context = l_rig.context();
    const QByteArray l_data("a\0b", 3);
    QVERIFY(l_context->writeFile(QStringLiteral("deep/down.bin"), l_data));
    QVERIFY(l_context->fileExists(QStringLiteral("deep/down.bin")));
    QCOMPARE(l_context->readFile(QStringLiteral("deep/down.bin")), l_data);
    QVERIFY(!l_context->writeFile(QStringLiteral("../escaped"), l_data));
    QVERIFY(!l_context->fileExists(QStringLiteral("../../config")));
}

void tst_PluginContext::servicesNeedToBeDeclared()
{
    ContextRig l_rig({});
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("add it to its \"offers\" list"));
    QVERIFY(!l_rig.context()->offerService(std::make_shared<NamedService>()));

    l_rig.info.offers = {QStringLiteral("test.dice")};
    QVERIFY(l_rig.context()->offerService(std::make_shared<NamedService>()));

    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("add it to its \"needs\" list"));
    QVERIFY(!l_rig.context()->service<NamedService>(QStringLiteral("test.dice")));
    l_rig.info.needs = {QStringLiteral("test.dice")};
    QVERIFY(l_rig.context()->service<NamedService>(QStringLiteral("test.dice")));
}

void tst_PluginContext::grantsHaveTheirLimits()
{
    ContextRig l_rig({QStringLiteral("permissions")});
    const auto l_context = l_rig.context();
    const Audience l_person = Audience::person(QStringLiteral("abcd1234"));
    QVERIFY(l_context->addPermission({QStringLiteral("dice.roll"), QStringLiteral("Roll"), QStringLiteral("fun")}));
    QVERIFY(l_context->addGrant(QStringLiteral("dice.roll"), l_person));
    QVERIFY(!l_context->addGrant(QStringLiteral("super"), l_person));
    QVERIFY(!l_context->addGrant(QStringLiteral("dice.roll"), Audience::person(QString())));
    QVERIFY(!l_context->addGrant(QStringLiteral("dice.roll"), Audience{}));
    QVERIFY(l_context->removeGrant(QStringLiteral("dice.roll"), l_person));
}

void tst_PluginContext::jobsOfTwoPluginsCanShareAName()
{
    ContextRig l_rig({QStringLiteral("scheduler")});
    const auto l_first = l_rig.context();
    l_rig.info.id = QStringLiteral("test.other");
    const auto l_second = l_rig.context();
    QVERIFY(l_first->addJob(QStringLiteral("nightly"), Schedule::daily(QTime(3, 0)), [] {}));
    QVERIFY(l_second->addJob(QStringLiteral("nightly"), Schedule::daily(QTime(4, 0)), [] {}));
    l_first->removeJob(QStringLiteral("nightly"));
    QVERIFY(!l_first->nextRunAt(QStringLiteral("nightly")));
    QVERIFY(l_second->nextRunAt(QStringLiteral("nightly")));
    QCOMPARE(l_second->nextRunAt(QStringLiteral("nightly"))->time(), QTime(4, 0));
}

void tst_PluginContext::logTemplatesOfTheServerStay()
{
    ContextRig l_rig({QStringLiteral("log")});
    const auto l_context = l_rig.context();
    QVERIFY(!l_context->addLogTemplate(log_type::Ban, QStringLiteral("nothing to see")));
    QVERIFY(l_context->addLogTemplate(QStringLiteral("dice"), QStringLiteral("rolled {message}")));
    QVERIFY(l_context->log({.type = QStringLiteral("dice"), .area = QStringLiteral("Hall"), .message = QStringLiteral("6")}));
    QCOMPARE(l_context->recentLog(QStringLiteral("Hall")), QStringList{QStringLiteral("rolled 6")});
}

void tst_PluginContext::actionsCanBeJoinedAndStarted()
{
    QSettings l_areas_ini(m_dir.filePath("blank_areas.ini"), QSettings::IniFormat);
    const PlayerDirectory l_players;
    ContextRig l_rig({QStringLiteral("actions")});
    World l_world(l_rig.rules.get(), &l_areas_ini);
    l_world.createFloor(QStringLiteral("Floor"));
    const auto l_actions = std::make_shared<Actions>(l_world, l_players, *l_rig.log);
    const MusicActions l_songs(*l_actions, l_world);
    l_rig.services.registerService(l_actions);

    const auto l_context = l_rig.context();
    QCOMPARE(l_context->actions(), QStringList({"play_ambience", "play_music", "request_song"}));
    const QString l_music = QStringLiteral("play_music");
    const QString l_song = QStringLiteral("song");
    QStringList l_heard;
    QVERIFY(l_context->addActionChange(l_music, 0, [l_song](const ActionInfo &, QVariantMap &f_values) {
        if (f_values[l_song] == QStringLiteral("old.opus")) {
            f_values[l_song] = QStringLiteral("new.opus");
        }
    }));
    QVERIFY(l_context->addActionCheck(l_music, 0, [l_song](const ActionInfo &f_info) {
        return f_info.values[l_song] == QStringLiteral("loud.opus") ? Refusal(QStringLiteral("Too loud.")) : std::nullopt;
    }));
    QVERIFY(l_context->addActionDone(l_music, 0, [l_song, &l_heard](const ActionInfo &f_info) {
        l_heard << f_info.actor.displayName() + QLatin1Char(' ') + f_info.values[l_song].toString();
    }));
    QVERIFY(!l_context->addActionDone(QStringLiteral("play_musik"), 0, [](const ActionInfo &) {}));

    QCOMPARE(l_context->perform(l_music, 0, {{l_song, QStringLiteral("old.opus")}}), Refusal());
    QCOMPARE(l_world.areaById(0)->currentMusic(), QStringLiteral("new.opus"));
    QCOMPARE(l_world.areaById(0)->musicPlayerBy(), QStringLiteral("test.plugin"));
    QCOMPARE(l_context->perform(l_music, 0, {{l_song, QStringLiteral("loud.opus")}}), Refusal(QStringLiteral("Too loud.")));
    QVERIFY(l_context->perform(l_music, 0, {}));
    // The source is an enum in the server and a word for plugins.
    const QString l_source = QStringLiteral("source");
    QVERIFY(l_context->perform(l_music, 0, {{l_song, QStringLiteral("a.opus")}, {l_source, QStringLiteral("palyed")}}));
    QVERIFY(l_context->perform(l_music, 0, {{l_song, QStringLiteral("a.opus")}, {l_source, 1}}));
    QCOMPARE(l_heard, QStringList({"test.plugin new.opus"}));

    QString l_heard_source;
    l_actions->addDone(l_music, 0, [&](const ActionInfo &f_info) { l_heard_source = f_info.values[l_source].toString(); }, QStringLiteral("other"));
    l_rig.services.unregisterEverythingOf(QStringLiteral("test.plugin"));
    QCOMPARE(l_context->perform(l_music, 0, {{l_song, QStringLiteral("a.opus")}, {l_source, QStringLiteral("jukebox")}}), Refusal());
    QCOMPARE(l_heard_source, QStringLiteral("jukebox"));
    QCOMPARE(l_context->perform(l_music, 0, {{l_song, QStringLiteral("loud.opus")}}, QStringLiteral("Bot")), Refusal());
    QCOMPARE(l_world.areaById(0)->musicPlayerBy(), QStringLiteral("Bot"));
    QCOMPARE(l_heard.size(), 1);

    ContextRig l_without({});
    l_without.services.registerService(l_actions);
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("add \"actions\""));
    QVERIFY(l_without.context()->perform(l_music, 0, {{l_song, QStringLiteral("a.opus")}}));
}

} // namespace unittests
} // namespace tests

QTEST_GUILESS_MAIN(tests::unittests::tst_PluginContext)

#include "tst_plugin_context.moc"
