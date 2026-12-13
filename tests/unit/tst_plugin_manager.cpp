// AI-generated: written by Claude.
#include "akashi/script_host.h"
#include "akashi/server_plugin_context.h"
#include "core/command_service.h"
#include "core/config_service.h"
#include "core/server_plugins.h"
#include "packets/packet_service.h"
#include "plugins/plugin_manager.h"
#include "plugins/service_registry.h"

#include <QCoreApplication>
#include <QDirIterator>
#include <QLockFile>
#include <QTemporaryDir>
#include <QTest>

#ifdef Q_OS_WIN
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace tests {
namespace unittests {

// A script host that reports whatever plugins a test hands it, so the
// manager's own work runs without any real interpreter.
class StubScriptHost : public akashi::ScriptHost
{
  public:
    QString runtime() const override { return QStringLiteral("stub"); }

    QList<akashi::PluginInfo> findPlugins(const QString &) override { return found; }
    bool startPlugin(akashi::PluginContext &f_context, const QString &) override
    {
        started.append(f_context.pluginId());
        contexts.insert(f_context.pluginId(), &f_context);
        return !broken.contains(f_context.pluginId());
    }
    void stopPlugin(const QString &f_plugin_id) override { stopped.append(f_plugin_id); }

    QList<akashi::PluginInfo> found;
    QStringList broken;
    QStringList started;
    QStringList stopped;
    QHash<QString, akashi::PluginContext *> contexts;
};

// A plugin directory with real fixture libraries in it and a manager over
// it. Replacing a file goes through QVERIFY in the tests: on Windows it
// only works when the server does not hold the installed file open.
struct NativeRig
{
    NativeRig()
    {
        commands = std::make_shared<akashi::CommandService>();
        services.registerService(commands);
        services.registerService(std::make_shared<akashi::ServerPluginStarter>());
        manager = std::make_unique<akashi::PluginManager>(&services, dir.path(), akashi::serverPluginSetup());
    }

    QString path(const QString &f_name) const
    {
#ifdef Q_OS_WIN
        return dir.filePath(f_name + QStringLiteral(".dll"));
#elif defined(Q_OS_MACOS)
        return dir.filePath(f_name + QStringLiteral(".dylib"));
#else
        return dir.filePath(f_name + QStringLiteral(".so"));
#endif
    }

    bool install(const char *f_fixture, const QString &f_name = QStringLiteral("base"))
    {
        const QString l_target = path(f_name);
        if (QFile::exists(l_target) && !QFile::remove(l_target)) {
            return false;
        }
        return QFile::copy(QString::fromUtf8(f_fixture), l_target);
    }

    // Which build is running, as told by its compiled code.
    QString runningCode(const QString &f_id = QStringLiteral("test.base")) const
    {
        const auto l_spec = commands->spec(f_id);
        return l_spec ? l_spec->description : QString();
    }

    QString version() const { return manager->pluginInfo(QStringLiteral("test.base"))->version.toString(); }
    akashi::PluginInfo::State state(const QString &f_id = QStringLiteral("test.base")) const { return manager->pluginInfo(f_id)->state; }

    // The plugin copies whose code is in memory right now, after letting
    // the event loop finish pending unloads.
    QStringList loadedCopies() const
    {
        QCoreApplication::processEvents();
        QStringList l_loaded;
        QDirIterator l_files(dir.filePath(QStringLiteral(".running")), QDir::Files, QDirIterator::Subdirectories);
        while (l_files.hasNext()) {
            const QString l_path = l_files.next();
#ifdef Q_OS_WIN
            const bool l_is_loaded = GetModuleHandleW(reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(l_path).utf16()));
#else
            void *l_handle = dlopen(QFile::encodeName(l_path).constData(), RTLD_LAZY | RTLD_NOLOAD);
            const bool l_is_loaded = l_handle;
            if (l_handle) {
                dlclose(l_handle);
            }
#endif
            if (l_is_loaded) {
                l_loaded.append(l_path);
            }
        }
        return l_loaded;
    }

    QTemporaryDir dir;
    akashi::ServiceRegistry services;
    std::shared_ptr<akashi::CommandService> commands;
    std::unique_ptr<akashi::PluginManager> manager;
};

// A manager over an empty directory with a stub host.
struct ScriptRig
{
    explicit ScriptRig(const QList<akashi::PluginInfo> &f_found) :
        host(std::make_shared<StubScriptHost>()),
        manager(&services, dir.path(), akashi::serverPluginSetup())
    {
        host->found = f_found;
        manager.scriptHosts().addHost(host, QStringLiteral("test"));
    }

    akashi::PluginInfo::State state(const QString &f_id) const { return manager.pluginInfo(f_id)->state; }
    QString error(const QString &f_id) const { return manager.pluginInfo(f_id)->error; }

    QTemporaryDir dir;
    akashi::ServiceRegistry services;
    std::shared_ptr<StubScriptHost> host;
    akashi::PluginManager manager;
};

static akashi::PluginInfo makeInfo(const QString &f_id, const QStringList &f_needs = {})
{
    akashi::PluginInfo l_info;
    l_info.id = f_id;
    l_info.runtime = QStringLiteral("stub");
    l_info.entry_path = f_id + QStringLiteral(".stub");
    l_info.needs = f_needs;
    return l_info;
}

class tst_PluginManager : public QObject
{
    Q_OBJECT

  private Q_SLOTS:
    void serviceIdentity();
    void emptyDirectorySucceeds();
    void nonexistentDirectorySucceeds();
    void pluginInfoForUnknownReturnsNullopt();
    void unloadUnknownPluginRefuses();
    void dependentsBlockUnloadWithoutCascade();
    void circlesNeverStart();
    void aFailureOnlyStopsWhatNeedsIt();
    void startRefusesADeclaration_data();
    void startRefusesADeclaration();
    void twoPluginsCannotOfferTheSame();
    void failedScriptLeavesNothingBehind();
    void aboutLeavesWithThePlugin();

    void reloadRunsTheNewFile();
    void reloadRestartsDependentsInOrder();
    void reloadRefusesFilesThatCannotRun_data();
    void reloadRefusesFilesThatCannotRun();
    void reloadGoesBackWhenTheNewVersionFails();
    void loadPicksUpAReplacedFile();
    void failedPluginLoadsOnceFixed();
    void startRemovesCopiesOfDeadServers();
    void unloadFreesTheCode();
    void reloadFreesTheOldCode();
    void unloadLeavesNothingOfThePluginInCore();
    void codeStaysWhileAServiceIsHeld();
    void codeStaysWhenATypeWasRegistered();

    void headerParsesFullManifest();
    void headerDefaultsEverythingButTheMarker();
    void headerInfersRuntimeFromExtension();
    void headerKeepsExplicitNeeds();
    void headerSurvivesNestedBraces();
    void headerRejectsMissingMarker();
    void headerRejectsBadJson();
    void headerRejectsUnknownExtension();
    void discoverySkipsScriptWithoutHost();

  private:
    QString writeScript(QTemporaryDir &f_dir, const QString &f_name, const QByteArray &f_content);

    akashi::ServiceRegistry m_services;
};

QString tst_PluginManager::writeScript(QTemporaryDir &f_dir, const QString &f_name, const QByteArray &f_content)
{
    const QString l_path = f_dir.filePath(f_name);
    // Fails the test here instead of returning a silent empty path.
    QFile l_file(l_path);
    if (!QTest::qVerify(l_file.open(QIODevice::WriteOnly | QIODevice::Text), "l_file.open(QIODevice::WriteOnly | QIODevice::Text)", qPrintable(l_path), __FILE__, __LINE__)) {
        return {};
    }
    l_file.write(f_content);
    l_file.close();
    return l_path;
}

void tst_PluginManager::serviceIdentity()
{
    QTemporaryDir l_tmp;
    akashi::PluginManager l_mgr(&m_services, l_tmp.path());
    QCOMPARE(l_mgr.serviceId(), QStringLiteral("akashi.plugins"));
    QCOMPARE(l_mgr.serviceVersion().major, 1);
}

void tst_PluginManager::emptyDirectorySucceeds()
{
    QTemporaryDir l_tmp;
    akashi::PluginManager l_mgr(&m_services, l_tmp.path());
    l_mgr.startPlugins();
    QVERIFY(l_mgr.plugins().isEmpty());
}

void tst_PluginManager::nonexistentDirectorySucceeds()
{
    akashi::PluginManager l_mgr(&m_services, QStringLiteral("/nonexistent/path"));
    l_mgr.startPlugins();
    QVERIFY(l_mgr.plugins().isEmpty());
}

void tst_PluginManager::pluginInfoForUnknownReturnsNullopt()
{
    QTemporaryDir l_tmp;
    akashi::PluginManager l_mgr(&m_services, l_tmp.path());
    QVERIFY(!l_mgr.pluginInfo(QStringLiteral("nonexistent")).has_value());
}

void tst_PluginManager::unloadUnknownPluginRefuses()
{
    QTemporaryDir l_tmp;
    akashi::PluginManager l_mgr(&m_services, l_tmp.path());
    l_mgr.startPlugins();
    QVERIFY(!l_mgr.unloadPlugin(QStringLiteral("nonexistent")));
}

void tst_PluginManager::dependentsBlockUnloadWithoutCascade()
{
    const QString l_base = QStringLiteral("akashi.base");
    const QString l_child = QStringLiteral("akashi.child");
    ScriptRig l_rig({makeInfo(l_base), makeInfo(l_child, {l_base})});
    l_rig.manager.startPlugins();
    QCOMPARE(l_rig.host->started, QStringList({l_base, l_child}));

    // The child still needs the base, so nothing is torn down.
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("these need it: akashi.child"));
    QVERIFY(!l_rig.manager.unloadPlugin(l_base));
    QCOMPARE(l_rig.manager.lastError(), QStringLiteral("these need it: akashi.child"));
    QCOMPARE(l_rig.state(l_base), akashi::PluginInfo::State::Started);
    QVERIFY(l_rig.host->stopped.isEmpty());

    // Cascading takes the child down first, then the base.
    QVERIFY(l_rig.manager.unloadPlugin(l_base, true));
    QCOMPARE(l_rig.host->stopped, QStringList({l_child, l_base}));
    QCOMPARE(l_rig.state(l_base), akashi::PluginInfo::State::Stopped);
    QCOMPARE(l_rig.state(l_child), akashi::PluginInfo::State::Stopped);
}

void tst_PluginManager::circlesNeverStart()
{
    ScriptRig l_rig({makeInfo(QStringLiteral("self"), {QStringLiteral("self")}),
                     makeInfo(QStringLiteral("egg"), {QStringLiteral("chicken")}),
                     makeInfo(QStringLiteral("chicken"), {QStringLiteral("egg")}),
                     makeInfo(QStringLiteral("other"))});
    for (int i = 0; i < 3; i++) {
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("go in a circle"));
    }
    l_rig.manager.startPlugins();

    QCOMPARE(l_rig.host->started, QStringList({QStringLiteral("other")}));
    QCOMPARE(l_rig.state(QStringLiteral("egg")), akashi::PluginInfo::State::Failed);
    QVERIFY(l_rig.error(QStringLiteral("egg")).endsWith(QStringLiteral("egg -> chicken -> egg")));
    QVERIFY(l_rig.error(QStringLiteral("self")).endsWith(QStringLiteral("self -> self")));

    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("needs chicken, which is not running"));
    QVERIFY(!l_rig.manager.loadPlugin(QStringLiteral("egg")));
}

void tst_PluginManager::aFailureOnlyStopsWhatNeedsIt()
{
    ScriptRig l_rig({makeInfo(QStringLiteral("a")),
                     makeInfo(QStringLiteral("b"), {QStringLiteral("a")}),
                     makeInfo(QStringLiteral("c"), {QStringLiteral("b")}),
                     makeInfo(QStringLiteral("d")),
                     makeInfo(QStringLiteral("e"), {QStringLiteral("d")}),
                     makeInfo(QStringLiteral("f"), {QStringLiteral("nothing")})});
    l_rig.host->broken = {QStringLiteral("a")};
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("a is not running: its script did not start"));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("b is not running: it needs a, which failed"));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("c is not running: it needs b, which failed"));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("f is not running: it needs nothing, which no plugin here provides"));
    l_rig.manager.startPlugins();

    QCOMPARE(l_rig.state(QStringLiteral("a")), akashi::PluginInfo::State::Failed);
    QCOMPARE(l_rig.state(QStringLiteral("b")), akashi::PluginInfo::State::Failed);
    QCOMPARE(l_rig.state(QStringLiteral("c")), akashi::PluginInfo::State::Failed);
    QCOMPARE(l_rig.state(QStringLiteral("d")), akashi::PluginInfo::State::Started);
    QCOMPARE(l_rig.state(QStringLiteral("e")), akashi::PluginInfo::State::Started);

    // Fixed ones start one by one, from the bottom.
    l_rig.host->broken.clear();
    QVERIFY(l_rig.manager.loadPlugin(QStringLiteral("a")));
    QVERIFY(l_rig.manager.loadPlugin(QStringLiteral("b")));
    QVERIFY(l_rig.error(QStringLiteral("b")).isEmpty());
}

void tst_PluginManager::startRefusesADeclaration_data()
{
    QTest::addColumn<QString>("id");
    QTest::addColumn<QStringList>("uses");
    QTest::addColumn<QString>("error");

    QTest::newRow("path in the id") << QStringLiteral("../evil") << QStringList() << QStringLiteral("may only have letters");
    QTest::newRow("word of the server") << QStringLiteral("core") << QStringList() << QStringLiteral("the program uses itself");
    QTest::newRow("unknown feature") << QStringLiteral("fine") << QStringList{QStringLiteral("telepathy")} << QStringLiteral("\"telepathy\", which this program does not know");
}

void tst_PluginManager::startRefusesADeclaration()
{
    QFETCH(QString, id);
    QFETCH(QStringList, uses);
    QFETCH(QString, error);

    akashi::PluginInfo l_info = makeInfo(id);
    l_info.uses = uses;
    ScriptRig l_rig({l_info});
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("is not running"));
    l_rig.manager.startPlugins();
    QVERIFY2(l_rig.error(id).contains(error), qPrintable(l_rig.error(id)));
    QVERIFY(l_rig.host->started.isEmpty());
}

void tst_PluginManager::twoPluginsCannotOfferTheSame()
{
    akashi::PluginInfo l_first = makeInfo(QStringLiteral("first"));
    akashi::PluginInfo l_second = makeInfo(QStringLiteral("second"));
    l_first.offers = {QStringLiteral("dice")};
    l_second.offers = {QStringLiteral("dice")};
    // Needing what is offered works the same as needing the plugin.
    ScriptRig l_rig({l_first, l_second, makeInfo(QStringLiteral("game"), {QStringLiteral("dice")})});
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("it offers dice, which first already provides"));
    l_rig.manager.startPlugins();
    QCOMPARE(l_rig.state(QStringLiteral("second")), akashi::PluginInfo::State::Failed);
    QCOMPARE(l_rig.state(QStringLiteral("game")), akashi::PluginInfo::State::Started);

    QVERIFY(l_rig.manager.unloadPlugin(QStringLiteral("first"), true));
    QCOMPARE(l_rig.state(QStringLiteral("game")), akashi::PluginInfo::State::Stopped);
    QVERIFY(l_rig.manager.loadPlugin(QStringLiteral("second")));
}

void tst_PluginManager::failedScriptLeavesNothingBehind()
{
    // Adds a command and then fails, like a script with an error at its end.
    class HalfHost : public StubScriptHost
    {
      public:
        bool startPlugin(akashi::PluginContext &f_context, const QString &f_path) override
        {
            akashi::CommandSpec l_spec;
            l_spec.name = QStringLiteral("half");
            StubScriptHost::startPlugin(f_context, f_path);
            return f_context.addCommand(l_spec, [](akashi::CommandContext &) {}) && false;
        }
    };
    NativeRig l_rig;
    auto l_host = std::make_shared<HalfHost>();
    akashi::PluginInfo l_info = makeInfo(QStringLiteral("half"));
    l_info.uses = {QStringLiteral("commands")};
    l_host->found = {l_info};
    l_rig.manager->scriptHosts().addHost(l_host, QStringLiteral("test"));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("half is not running"));
    l_rig.manager->startPlugins();

    QVERIFY(!l_rig.commands->contains(QStringLiteral("half")));
    // The host drops the script after its command is gone.
    QCOMPARE(l_host->stopped, QStringList({QStringLiteral("half")}));
}

void tst_PluginManager::aboutLeavesWithThePlugin()
{
    const QString l_id = QStringLiteral("akashi.credited");
    akashi::PluginInfo l_info = makeInfo(l_id);
    l_info.about = QStringLiteral("Made by the test suite.");
    ScriptRig l_rig({l_info});
    l_rig.manager.startPlugins();

    // The declared line shows while the plugin runs, unless it sets another.
    QCOMPARE(l_rig.manager.abouts().value(l_id), QStringLiteral("Made by the test suite."));
    l_rig.host->contexts.value(l_id)->setAbout(QStringLiteral("Runs on stub 1.0."));
    QCOMPARE(l_rig.manager.abouts().value(l_id), QStringLiteral("Runs on stub 1.0."));
    QCOMPARE(l_rig.manager.abouts().size(), 1);

    QVERIFY(l_rig.manager.unloadPlugin(l_id));
    QVERIFY(l_rig.manager.abouts().isEmpty());
}

void tst_PluginManager::reloadRunsTheNewFile()
{
    NativeRig l_rig;
    QVERIFY(l_rig.install(FIXTURE_FILE_base_v1));
    l_rig.manager->startPlugins();
    QCOMPARE(l_rig.runningCode(), QStringLiteral("base_v1 start 1"));

    // The file can be replaced while the plugin runs, and that alone
    // changes nothing.
    QVERIFY(l_rig.install(FIXTURE_FILE_base_v2));
    QCOMPARE(l_rig.runningCode(), QStringLiteral("base_v1 start 1"));

    QVERIFY(l_rig.manager->reloadPlugin(QStringLiteral("test.base")));
    QCOMPARE(l_rig.runningCode(), QStringLiteral("base_v2 start 1"));
    QCOMPARE(l_rig.version(), QStringLiteral("2.0.0"));

    // Reloading an unchanged file starts over with fresh static variables.
    QVERIFY(l_rig.manager->reloadPlugin(QStringLiteral("test.base")));
    QCOMPARE(l_rig.runningCode(), QStringLiteral("base_v2 start 1"));
}

void tst_PluginManager::reloadRestartsDependentsInOrder()
{
    NativeRig l_rig;
    QVERIFY(l_rig.install(FIXTURE_FILE_base_v1));
    QVERIFY(l_rig.install(FIXTURE_FILE_child, QStringLiteral("child")));

    // A script on top of the child: two steps away from the base.
    auto l_host = std::make_shared<StubScriptHost>();
    l_host->found = {makeInfo(QStringLiteral("test.script"), {QStringLiteral("test.child")}),
                     makeInfo(QStringLiteral("test.stopped"), {QStringLiteral("test.base")})};
    l_rig.manager->scriptHosts().addHost(l_host, QStringLiteral("test"));
    l_rig.manager->startPlugins();

    // A dependent somebody turned off stays off.
    QVERIFY(l_rig.manager->unloadPlugin(QStringLiteral("test.stopped")));

    QStringList l_loaded;
    connect(l_rig.manager.get(), &akashi::PluginManager::pluginLoaded, this, [&l_loaded](const QString &f_id) { l_loaded.append(f_id); });
    QVERIFY(l_rig.install(FIXTURE_FILE_base_v2));
    QVERIFY(l_rig.manager->reloadPlugin(QStringLiteral("test.base")));

    QCOMPARE(l_loaded, QStringList({QStringLiteral("test.base"), QStringLiteral("test.child"), QStringLiteral("test.script")}));
    QCOMPARE(l_rig.state(QStringLiteral("test.child")), akashi::PluginInfo::State::Started);
    QCOMPARE(l_rig.state(QStringLiteral("test.script")), akashi::PluginInfo::State::Started);
    QCOMPARE(l_rig.state(QStringLiteral("test.stopped")), akashi::PluginInfo::State::Stopped);
}

void tst_PluginManager::reloadRefusesFilesThatCannotRun_data()
{
    QTest::addColumn<QString>("fixture");
    QTest::addColumn<QString>("warning");

    QTest::newRow("file gone") << QString() << QStringLiteral("missing or not a plugin");
    QTest::newRow("not a library") << QStringLiteral(__FILE__) << QStringLiteral("missing or not a plugin");
    QTest::newRow("another plugin") << QStringLiteral(FIXTURE_FILE_child) << QStringLiteral("now holds the plugin test.child");
    QTest::newRow("need not running") << QStringLiteral(FIXTURE_FILE_base_needy) << QStringLiteral("needs test.missing, which is not running");
    QTest::newRow("needs its dependent") << QStringLiteral(FIXTURE_FILE_base_circular) << QStringLiteral("needs test.child, which needs it in turn");
    QTest::newRow("old SDK") << QStringLiteral(FIXTURE_FILE_base_old_sdk) << QStringLiteral("built for plugin SDK 1 and this program has 3");
    QTest::newRow("other server's internals") << QStringLiteral(FIXTURE_FILE_base_other_headers) << QStringLiteral("internals");
    QTest::newRow("unknown feature") << QStringLiteral(FIXTURE_FILE_base_unknown_feature) << QStringLiteral("telepathy");
}

void tst_PluginManager::reloadRefusesFilesThatCannotRun()
{
    QFETCH(QString, fixture);
    QFETCH(QString, warning);

    NativeRig l_rig;
    QVERIFY(l_rig.install(FIXTURE_FILE_base_v1));
    QVERIFY(l_rig.install(FIXTURE_FILE_child, QStringLiteral("child")));
    l_rig.manager->startPlugins();

    QStringList l_stopped;
    connect(l_rig.manager.get(), &akashi::PluginManager::pluginAboutToUnload, this, [&l_stopped](const QString &f_id) { l_stopped.append(f_id); });

    if (fixture.isEmpty()) {
        QVERIFY(QFile::remove(l_rig.path(QStringLiteral("base"))));
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Cannot copy"));
    }
    else {
        QVERIFY(l_rig.install(qPrintable(fixture)));
    }
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(warning));
    QVERIFY(!l_rig.manager->reloadPlugin(QStringLiteral("test.base")));

    // Refused before anything stopped.
    QVERIFY(l_stopped.isEmpty());
    QCOMPARE(l_rig.runningCode(), QStringLiteral("base_v1 start 1"));
    QCOMPARE(l_rig.version(), QStringLiteral("1.0.0"));
}

void tst_PluginManager::reloadGoesBackWhenTheNewVersionFails()
{
    NativeRig l_rig;
    QVERIFY(l_rig.install(FIXTURE_FILE_base_v1));
    QVERIFY(l_rig.install(FIXTURE_FILE_child, QStringLiteral("child")));
    l_rig.manager->startPlugins();

    // The broken build registers its command before it gives up, so the
    // old version only starts again if that was cleaned away.
    QVERIFY(l_rig.install(FIXTURE_FILE_base_broken));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("it did not start"));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("going back to v1.0.0"));
    QVERIFY(!l_rig.manager->reloadPlugin(QStringLiteral("test.base")));

    QCOMPARE(l_rig.runningCode(), QStringLiteral("base_v1 start 1"));
    QCOMPARE(l_rig.version(), QStringLiteral("1.0.0"));
    QCOMPARE(l_rig.state(), akashi::PluginInfo::State::Started);
    QCOMPARE(l_rig.state(QStringLiteral("test.child")), akashi::PluginInfo::State::Started);

    // The next good file still goes in.
    QVERIFY(l_rig.install(FIXTURE_FILE_base_v2));
    QVERIFY(l_rig.manager->reloadPlugin(QStringLiteral("test.base")));
    QCOMPARE(l_rig.runningCode(), QStringLiteral("base_v2 start 1"));
}

void tst_PluginManager::loadPicksUpAReplacedFile()
{
    NativeRig l_rig;
    QVERIFY(l_rig.install(FIXTURE_FILE_base_v1));
    l_rig.manager->startPlugins();

    QVERIFY(l_rig.manager->unloadPlugin(QStringLiteral("test.base")));
    QVERIFY(l_rig.runningCode().isEmpty());
    QVERIFY(l_rig.install(FIXTURE_FILE_base_v2));
    QVERIFY(l_rig.manager->loadPlugin(QStringLiteral("test.base")));
    QCOMPARE(l_rig.runningCode(), QStringLiteral("base_v2 start 1"));
    QCOMPARE(l_rig.version(), QStringLiteral("2.0.0"));
}

void tst_PluginManager::failedPluginLoadsOnceFixed()
{
    NativeRig l_rig;
    QVERIFY(l_rig.install(FIXTURE_FILE_base_broken));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("it did not start"));
    l_rig.manager->startPlugins();
    QCOMPARE(l_rig.state(), akashi::PluginInfo::State::Failed);
    QVERIFY(l_rig.runningCode().isEmpty());

    QVERIFY(l_rig.install(FIXTURE_FILE_base_v2));
    QVERIFY(l_rig.manager->reloadPlugin(QStringLiteral("test.base")));
    QCOMPARE(l_rig.runningCode(), QStringLiteral("base_v2 start 1"));
}

void tst_PluginManager::startRemovesCopiesOfDeadServers()
{
    NativeRig l_rig;
    const QString l_dead = l_rig.dir.filePath(QStringLiteral(".running/dead"));
    QVERIFY(QDir().mkpath(l_dead + QStringLiteral("/1")));
    QVERIFY(QFile::copy(QStringLiteral(FIXTURE_FILE_base_v1), l_dead + QStringLiteral("/1/base.dll")));

    // A second server on the same directory keeps what it runs from.
    const QString l_alive = l_rig.dir.filePath(QStringLiteral(".running/alive"));
    QVERIFY(QDir().mkpath(l_alive));
    QLockFile l_lock(l_alive + QStringLiteral("/lock"));
    QVERIFY(l_lock.tryLock(0));

    QVERIFY(l_rig.install(FIXTURE_FILE_base_v1));
    l_rig.manager->startPlugins();
    QVERIFY(!QFileInfo::exists(l_dead));
    QVERIFY(QFileInfo::exists(l_alive));
    QCOMPARE(l_rig.runningCode(), QStringLiteral("base_v1 start 1"));
}

void tst_PluginManager::unloadFreesTheCode()
{
    NativeRig l_rig;
    QVERIFY(l_rig.install(FIXTURE_FILE_base_v1));
    l_rig.manager->startPlugins();
    QCOMPARE(l_rig.loadedCopies().size(), 1);

    QVERIFY(l_rig.manager->unloadPlugin(QStringLiteral("test.base")));
    QCOMPARE(l_rig.loadedCopies(), QStringList());
}

void tst_PluginManager::reloadFreesTheOldCode()
{
    NativeRig l_rig;
    QVERIFY(l_rig.install(FIXTURE_FILE_base_v1));
    l_rig.manager->startPlugins();

    // Only the running version is in memory, however often it changes -
    // also after a version that failed.
    QVERIFY(l_rig.install(FIXTURE_FILE_base_v2));
    for (int i = 0; i < 5; i++) {
        QVERIFY(l_rig.manager->reloadPlugin(QStringLiteral("test.base")));
        QCOMPARE(l_rig.loadedCopies().size(), 1);
    }
    QVERIFY(l_rig.install(FIXTURE_FILE_base_broken));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("it did not start"));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("going back to v2.0.0"));
    QVERIFY(!l_rig.manager->reloadPlugin(QStringLiteral("test.base")));
    QCOMPARE(l_rig.loadedCopies().size(), 1);
    QCOMPARE(l_rig.runningCode(), QStringLiteral("base_v2 start 1"));
}

void tst_PluginManager::unloadLeavesNothingOfThePluginInCore()
{
    NativeRig l_rig;
    auto l_packets = std::make_shared<akashi::PacketService>();
    auto l_config = std::make_shared<akashi::ConfigService>(l_rig.dir.filePath(QStringLiteral("config")));
    QVERIFY(l_rig.services.registerService(l_packets));
    QVERIFY(l_rig.services.registerService(l_config));
    QVERIFY(l_rig.install(FIXTURE_FILE_base_v1));
    l_rig.manager->startPlugins();

    // A string literal from the plugin's code, kept the way core keeps the
    // strings in its log queue.
    const QString l_literal = l_rig.commands->spec(QStringLiteral("test.base"))->name;
    QVERIFY(l_packets->handlers().handler(QStringLiteral("FX")));
    QCOMPARE(l_config->value(QStringLiteral("plugins/test.base"), QStringLiteral("number")).toInt(), 5);

    QVERIFY(l_rig.manager->unloadPlugin(QStringLiteral("test.base")));
    QCOMPARE(l_rig.loadedCopies(), QStringList());

    // Each of these would run or read the plugin's code if it were left.
    QCOMPARE(l_literal, QStringLiteral("test.base"));
    QVERIFY(!l_packets->handlers().handler(QStringLiteral("FX")));
    const QVariantMap l_left = l_config->settings(QStringLiteral("shared"))->value(QStringLiteral("left")).toMap();
    QCOMPARE(l_left.value(QStringLiteral("text")).toString(), QStringLiteral("by the plugin"));
    l_config->reload();
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("no declared setting"));
    QVERIFY(!l_config->value(QStringLiteral("plugins/test.base"), QStringLiteral("number")).isValid());
}

void tst_PluginManager::codeStaysWhileAServiceIsHeld()
{
    NativeRig l_rig;
    QVERIFY(l_rig.install(FIXTURE_FILE_base_v1));
    l_rig.manager->startPlugins();

    const std::shared_ptr<akashi::Service> l_held = l_rig.services.find(QStringLiteral("test.service"));
    QVERIFY(l_held);
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("stays in memory.*its service test.service"));
    QVERIFY(l_rig.manager->unloadPlugin(QStringLiteral("test.base")));

    QCOMPARE(l_rig.loadedCopies().size(), 1);
    QCOMPARE(l_held->serviceId(), QStringLiteral("test.service"));
}

void tst_PluginManager::codeStaysWhenATypeWasRegistered()
{
    NativeRig l_rig;
    QVERIFY(l_rig.install(FIXTURE_FILE_base_typed));
    l_rig.manager->startPlugins();

    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("stays in memory.*the type FixtureType"));
    QVERIFY(l_rig.manager->unloadPlugin(QStringLiteral("test.base")));
    QCOMPARE(l_rig.loadedCopies().size(), 1);

    // It can still be updated; only the memory is not given back.
    QVERIFY(l_rig.install(FIXTURE_FILE_base_v2));
    QVERIFY(l_rig.manager->loadPlugin(QStringLiteral("test.base")));
    QCOMPARE(l_rig.runningCode(), QStringLiteral("base_v2 start 1"));
}

void tst_PluginManager::headerParsesFullManifest()
{
    QTemporaryDir l_tmp;
    const QString l_path = writeScript(l_tmp, "greeter.lua", R"(--[[ akashi-plugin
{
    "id": "akashi.greeter",
    "version": "2.3.4",
    "uses": ["commands"],
    "needs": ["akashi.other"],
    "offers": ["greetings"],
    "about": "The greeter, by example."
}
--]]
print("hi")
)");

    const auto l_info = akashi::readScriptHeader(l_path);
    QVERIFY(l_info.has_value());
    QCOMPARE(l_info->id, QStringLiteral("akashi.greeter"));
    QCOMPARE(l_info->version.toString(), QStringLiteral("2.3.4"));
    QCOMPARE(l_info->runtime, QStringLiteral("lua"));
    QCOMPARE(l_info->entry_path, l_path);
    // The host is added in front of the declared needs.
    QCOMPARE(l_info->needs, QStringList({"script-host.lua", "akashi.other"}));
    QCOMPARE(l_info->uses, QStringList({"commands"}));
    QCOMPARE(l_info->offers, QStringList({"greetings"}));
    QCOMPARE(l_info->about, QStringLiteral("The greeter, by example."));
}

void tst_PluginManager::headerDefaultsEverythingButTheMarker()
{
    QTemporaryDir l_tmp;
    const QString l_path = writeScript(l_tmp, "tiny.lua", "--[[ akashi-plugin {} ]]\n");

    const auto l_info = akashi::readScriptHeader(l_path);
    QVERIFY(l_info.has_value());
    QCOMPARE(l_info->id, QStringLiteral("tiny"));
    QCOMPARE(l_info->version.toString(), QStringLiteral("1.0.0"));
    QCOMPARE(l_info->needs, QStringList({"script-host.lua"}));
    QVERIFY(l_info->uses.isEmpty());
}

void tst_PluginManager::headerInfersRuntimeFromExtension()
{
    QTemporaryDir l_tmp;
    const QString l_path = writeScript(l_tmp, "tiny.py", "\"\"\"akashi-plugin {}\"\"\"\n");

    const auto l_info = akashi::readScriptHeader(l_path);
    QVERIFY(l_info.has_value());
    QCOMPARE(l_info->runtime, QStringLiteral("python"));
    QCOMPARE(l_info->needs, QStringList({"script-host.python"}));
}

void tst_PluginManager::headerKeepsExplicitNeeds()
{
    QTemporaryDir l_tmp;
    const QString l_path = writeScript(l_tmp, "explicit.lua",
                                       R"(--[[ akashi-plugin {"needs": ["script-host.lua"]} ]])");

    const auto l_info = akashi::readScriptHeader(l_path);
    QVERIFY(l_info.has_value());
    // A declared host is not doubled.
    QCOMPARE(l_info->needs, QStringList({"script-host.lua"}));
}

void tst_PluginManager::headerSurvivesNestedBraces()
{
    QTemporaryDir l_tmp;
    const QString l_path = writeScript(l_tmp, "nested.lua",
                                       R"(--[[ akashi-plugin {"id": "akashi.nested", "extras": {"depth": {"more": 1}}} ]])");

    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("has a field nobody reads: extras"));
    const auto l_info = akashi::readScriptHeader(l_path);
    QVERIFY(l_info.has_value());
    QCOMPARE(l_info->id, QStringLiteral("akashi.nested"));
}

void tst_PluginManager::headerRejectsMissingMarker()
{
    QTemporaryDir l_tmp;
    const QString l_path = writeScript(l_tmp, "plain.lua", "print(\"just a script\")\n");

    QVERIFY(!akashi::readScriptHeader(l_path).has_value());
}

void tst_PluginManager::headerRejectsBadJson()
{
    QTemporaryDir l_tmp;
    const QString l_unclosed = writeScript(l_tmp, "unclosed.lua", "--[[ akashi-plugin { \"id\": \"x\" ]]\n");
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("No declaration object"));
    QVERIFY(!akashi::readScriptHeader(l_unclosed).has_value());

    const QString l_garbage = writeScript(l_tmp, "garbage.lua", "--[[ akashi-plugin {id: nope,} ]]\n");
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Unreadable declaration header"));
    QVERIFY(!akashi::readScriptHeader(l_garbage).has_value());
}

void tst_PluginManager::headerRejectsUnknownExtension()
{
    QTemporaryDir l_tmp;
    const QString l_path = writeScript(l_tmp, "mystery.rb", "# akashi-plugin {}\n");

    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("No runtime"));
    QVERIFY(!akashi::readScriptHeader(l_path).has_value());
}

void tst_PluginManager::discoverySkipsScriptWithoutHost()
{
    QTemporaryDir l_tmp;
    writeScript(l_tmp, "orphan.lua", "--[[ akashi-plugin {\"id\": \"akashi.orphan\"} ]]\n");

    // Hosts do their own scanning; with no host running, nobody reports
    // the file and it never becomes a plugin.
    akashi::PluginManager l_mgr(&m_services, l_tmp.path());
    l_mgr.startPlugins();
    QVERIFY(!l_mgr.pluginInfo(QStringLiteral("akashi.orphan")).has_value());
}

} // namespace unittests
} // namespace tests

QTEST_GUILESS_MAIN(tests::unittests::tst_PluginManager)

#include "tst_plugin_manager.moc"
