// AI-generated: written by Claude.
#include "akashi/config_store.h"
#include "akashi/plugin.h"
#include "akashi/script_plugin_host.h"
#include "akashi/service_registry.h"
#include "core/command_registry.h"
#include "core/plugin_manager.h"
#include "proto/packet_service.h"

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

class StubPlugin : public QObject, public akashi::IPlugin
{
    Q_OBJECT
    Q_INTERFACES(akashi::IPlugin)

  public:
    explicit StubPlugin(const QString &f_id) :
        m_id(f_id) {}

    QString id() const override { return m_id; }
    akashi::ServiceVersion pluginVersion() const override { return {1, 0, 0}; }

    bool load(akashi::ServiceRegistry &) override
    {
        load_order.append(m_id);
        return m_load_result;
    }
    bool init(akashi::ServiceRegistry &) override
    {
        init_order.append(m_id);
        return m_init_result;
    }
    void started(akashi::ServiceRegistry &) override { started_order.append(m_id); }
    void shutdown(akashi::ServiceRegistry &) override { shutdown_order.append(m_id); }

    bool m_load_result = true;
    bool m_init_result = true;

    static QStringList load_order;
    static QStringList init_order;
    static QStringList started_order;
    static QStringList shutdown_order;

    static void resetOrder()
    {
        load_order.clear();
        init_order.clear();
        started_order.clear();
        shutdown_order.clear();
    }

  private:
    QString m_id;
};

QStringList StubPlugin::load_order;
QStringList StubPlugin::init_order;
QStringList StubPlugin::started_order;
QStringList StubPlugin::shutdown_order;

// A script host that reports whatever manifests a test hands it, so the
// manager's dependency handling runs without any real interpreter.
class StubScriptHost : public akashi::IScriptPluginHost
{
  public:
    QString serviceId() const override { return QStringLiteral("akashi.script-host.stub"); }
    akashi::ServiceVersion serviceVersion() const override { return {1, 0, 0}; }
    QString runtime() const override { return QStringLiteral("stub"); }

    QList<akashi::PluginInfo> discoverScriptPlugins(const QString &) override { return manifests; }
    bool loadScriptPlugin(const QString &f_plugin_id, const QString &) override
    {
        loaded.append(f_plugin_id);
        return true;
    }
    void unloadScriptPlugin(const QString &f_plugin_id) override { unloaded.append(f_plugin_id); }

    QList<akashi::PluginInfo> manifests;
    QStringList loaded;
    QStringList unloaded;
};

// A plugin directory with real fixture libraries in it and a manager over
// it. Replacing a file goes through QVERIFY in the tests: on Windows it
// only works when the server does not hold the installed file open.
struct NativeRig
{
    NativeRig()
    {
        commands = std::make_shared<akashi::CommandRegistry>();
        services.registerService(commands);
        manager = std::make_unique<akashi::PluginManager>(&services, dir.path());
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
    std::shared_ptr<akashi::CommandRegistry> commands;
    std::unique_ptr<akashi::PluginManager> manager;
};

static akashi::PluginInfo makeManifest(const QString &f_id, const QStringList &f_dependencies)
{
    akashi::PluginInfo l_info;
    l_info.id = f_id;
    l_info.runtime = QStringLiteral("stub");
    l_info.entry_path = f_id + QStringLiteral(".stub");
    l_info.dependencies = f_dependencies;
    return l_info;
}

class tst_PluginManager : public QObject
{
    Q_OBJECT

  private Q_SLOTS:
    void init();

    void serviceIdentity();
    void emptyDirectorySucceeds();
    void nonexistentDirectorySucceeds();
    void pluginInfoForUnknownReturnsNullopt();
    void unloadUnknownPluginRefuses();
    void dependentsBlockUnloadWithoutCascade();
    void scriptDependencyCyclesNeverLoad();
    void cleanupRemovesRegistrations();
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
    void headerKeepsExplicitDependencies();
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

void tst_PluginManager::init()
{
    StubPlugin::resetOrder();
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
    QVERIFY(l_mgr.startPlugins());
    QVERIFY(l_mgr.plugins().isEmpty());
}

void tst_PluginManager::nonexistentDirectorySucceeds()
{
    akashi::PluginManager l_mgr(&m_services, QStringLiteral("/nonexistent/path"));
    QVERIFY(l_mgr.startPlugins());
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
    QTemporaryDir l_tmp;
    akashi::ServiceRegistry l_services;
    auto l_host = std::make_shared<StubScriptHost>();
    l_host->manifests = {makeManifest(QStringLiteral("akashi.base"), {}),
                         makeManifest(QStringLiteral("akashi.child"), {QStringLiteral("akashi.base")})};
    QVERIFY(l_services.registerService(l_host));

    akashi::PluginManager l_mgr(&l_services, l_tmp.path());
    QVERIFY(l_mgr.startPlugins());
    QCOMPARE(l_mgr.pluginInfo(QStringLiteral("akashi.base"))->state, akashi::PluginInfo::State::Started);
    QCOMPARE(l_mgr.pluginInfo(QStringLiteral("akashi.child"))->state, akashi::PluginInfo::State::Started);

    // The child still depends on the base, so the base refuses to go alone
    // and nothing is torn down.
    QVERIFY(!l_mgr.unloadPlugin(QStringLiteral("akashi.base")));
    QCOMPARE(l_mgr.pluginInfo(QStringLiteral("akashi.base"))->state, akashi::PluginInfo::State::Started);
    QVERIFY(l_host->unloaded.isEmpty());

    // Cascading takes the child down first, then the base.
    QVERIFY(l_mgr.unloadPlugin(QStringLiteral("akashi.base"), true));
    QCOMPARE(l_host->unloaded, QStringList({QStringLiteral("akashi.child"), QStringLiteral("akashi.base")}));
    QCOMPARE(l_mgr.pluginInfo(QStringLiteral("akashi.base"))->state, akashi::PluginInfo::State::Discovered);
    QCOMPARE(l_mgr.pluginInfo(QStringLiteral("akashi.child"))->state, akashi::PluginInfo::State::Discovered);
}

void tst_PluginManager::scriptDependencyCyclesNeverLoad()
{
    QTemporaryDir l_tmp;
    akashi::ServiceRegistry l_services;
    auto l_host = std::make_shared<StubScriptHost>();
    l_host->manifests = {makeManifest(QStringLiteral("akashi.self"), {QStringLiteral("akashi.self")}),
                         makeManifest(QStringLiteral("akashi.egg"), {QStringLiteral("akashi.chicken")}),
                         makeManifest(QStringLiteral("akashi.chicken"), {QStringLiteral("akashi.egg")})};
    QVERIFY(l_services.registerService(l_host));

    // A self-dependency or a cycle can never become ready: the load pass
    // stops when nothing moves, warns about each one, and startPlugins
    // still finishes instead of spinning.
    akashi::PluginManager l_mgr(&l_services, l_tmp.path());
    for (int i = 0; i < 3; i++) {
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("not started"));
    }
    QVERIFY(l_mgr.startPlugins());

    QVERIFY(l_host->loaded.isEmpty());
    QCOMPARE(l_mgr.pluginInfo(QStringLiteral("akashi.self"))->state, akashi::PluginInfo::State::Discovered);
    QCOMPARE(l_mgr.pluginInfo(QStringLiteral("akashi.egg"))->state, akashi::PluginInfo::State::Discovered);
    QCOMPARE(l_mgr.pluginInfo(QStringLiteral("akashi.chicken"))->state, akashi::PluginInfo::State::Discovered);

    // A cycle member also refuses a direct load while its partner is stuck.
    QVERIFY(!l_mgr.loadPlugin(QStringLiteral("akashi.egg")));
}

void tst_PluginManager::cleanupRemovesRegistrations()
{
    akashi::ServiceRegistry l_services;
    auto l_commands = std::make_shared<akashi::CommandRegistry>();
    l_services.registerService(l_commands);

    akashi::CommandSpec l_spec;
    l_spec.name = QStringLiteral("test_cmd");
    l_spec.gate = {QStringLiteral("none")};
    l_commands->registerCommand(
        l_spec, [](akashi::CommandContext &) {}, QStringLiteral("test.plugin"));

    QVERIFY(l_commands->contains(QStringLiteral("test_cmd")));
    l_commands->unregisterAll(QStringLiteral("test.plugin"));
    QVERIFY(!l_commands->contains(QStringLiteral("test_cmd")));
}

void tst_PluginManager::aboutLeavesWithThePlugin()
{
    QTemporaryDir l_tmp;
    akashi::ServiceRegistry l_services;
    auto l_host = std::make_shared<StubScriptHost>();
    akashi::PluginInfo l_manifest = makeManifest(QStringLiteral("akashi.credited"), {});
    l_manifest.about = QStringLiteral("Made by the test suite.");
    l_host->manifests = {l_manifest};
    QVERIFY(l_services.registerService(l_host));

    akashi::PluginManager l_mgr(&l_services, l_tmp.path());
    QVERIFY(l_mgr.startPlugins());

    // The manifest's line shows while the plugin runs.
    QCOMPARE(l_mgr.abouts().value(QStringLiteral("akashi.credited")), QStringLiteral("Made by the test suite."));

    // A runtime override replaces it; unknown ids and empty text are refused.
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Refused about text"));
    l_mgr.registerAbout(QStringLiteral("akashi.ghost"), QStringLiteral("nobody"));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Refused about text"));
    l_mgr.registerAbout(QStringLiteral("akashi.credited"), QString());
    l_mgr.registerAbout(QStringLiteral("akashi.credited"), QStringLiteral("Runs on stub 1.0."));
    QCOMPARE(l_mgr.abouts().value(QStringLiteral("akashi.credited")), QStringLiteral("Runs on stub 1.0."));
    QCOMPARE(l_mgr.abouts().size(), 1);

    // An unloaded plugin's line leaves /about with it.
    QVERIFY(l_mgr.unloadPlugin(QStringLiteral("akashi.credited")));
    QVERIFY(l_mgr.abouts().isEmpty());
}

void tst_PluginManager::reloadRunsTheNewFile()
{
    NativeRig l_rig;
    QVERIFY(l_rig.install(FIXTURE_FILE_base_v1));
    QVERIFY(l_rig.manager->startPlugins());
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
    l_host->manifests = {makeManifest(QStringLiteral("test.script"), {QStringLiteral("test.child")}),
                         makeManifest(QStringLiteral("test.stopped"), {QStringLiteral("test.base")})};
    QVERIFY(l_rig.services.registerService(l_host));
    QVERIFY(l_rig.manager->startPlugins());

    // A dependent somebody turned off stays off.
    QVERIFY(l_rig.manager->unloadPlugin(QStringLiteral("test.stopped")));

    QStringList l_loaded;
    connect(l_rig.manager.get(), &akashi::PluginManager::pluginLoaded, this, [&l_loaded](const QString &f_id) { l_loaded.append(f_id); });
    QVERIFY(l_rig.install(FIXTURE_FILE_base_v2));
    QVERIFY(l_rig.manager->reloadPlugin(QStringLiteral("test.base")));

    QCOMPARE(l_loaded, QStringList({QStringLiteral("test.base"), QStringLiteral("test.child"), QStringLiteral("test.script")}));
    QCOMPARE(l_rig.state(QStringLiteral("test.child")), akashi::PluginInfo::State::Started);
    QCOMPARE(l_rig.state(QStringLiteral("test.script")), akashi::PluginInfo::State::Started);
    QCOMPARE(l_rig.state(QStringLiteral("test.stopped")), akashi::PluginInfo::State::Discovered);
}

void tst_PluginManager::reloadRefusesFilesThatCannotRun_data()
{
    QTest::addColumn<QString>("fixture");
    QTest::addColumn<QString>("warning");

    QTest::newRow("file gone") << QString() << QStringLiteral("missing or not a plugin");
    QTest::newRow("not a library") << QStringLiteral(__FILE__) << QStringLiteral("missing or not a plugin");
    QTest::newRow("another plugin") << QStringLiteral(FIXTURE_FILE_child) << QStringLiteral("holds plugin");
    QTest::newRow("dependency not running") << QStringLiteral(FIXTURE_FILE_base_needy) << QStringLiteral("which is not running");
    QTest::newRow("depends on its dependent") << QStringLiteral(FIXTURE_FILE_base_cyclic) << QStringLiteral("which depends on it");
}

void tst_PluginManager::reloadRefusesFilesThatCannotRun()
{
    QFETCH(QString, fixture);
    QFETCH(QString, warning);

    NativeRig l_rig;
    QVERIFY(l_rig.install(FIXTURE_FILE_base_v1));
    QVERIFY(l_rig.install(FIXTURE_FILE_child, QStringLiteral("child")));
    QVERIFY(l_rig.manager->startPlugins());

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
    QVERIFY(l_rig.manager->startPlugins());

    // The broken build registers its command before it gives up, so the
    // old version only starts again if that was cleaned away.
    QVERIFY(l_rig.install(FIXTURE_FILE_base_broken));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("load\\(\\) returned false"));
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
    QVERIFY(l_rig.manager->startPlugins());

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
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("load\\(\\) returned false"));
    QVERIFY(l_rig.manager->startPlugins());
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
    QVERIFY(l_rig.manager->startPlugins());
    QVERIFY(!QFileInfo::exists(l_dead));
    QVERIFY(QFileInfo::exists(l_alive));
    QCOMPARE(l_rig.runningCode(), QStringLiteral("base_v1 start 1"));
}

void tst_PluginManager::unloadFreesTheCode()
{
    NativeRig l_rig;
    QVERIFY(l_rig.install(FIXTURE_FILE_base_v1));
    QVERIFY(l_rig.manager->startPlugins());
    QCOMPARE(l_rig.loadedCopies().size(), 1);

    QVERIFY(l_rig.manager->unloadPlugin(QStringLiteral("test.base")));
    QCOMPARE(l_rig.loadedCopies(), QStringList());
}

void tst_PluginManager::reloadFreesTheOldCode()
{
    NativeRig l_rig;
    QVERIFY(l_rig.install(FIXTURE_FILE_base_v1));
    QVERIFY(l_rig.manager->startPlugins());

    // Only the running version is in memory, however often it changes -
    // also after a version that failed.
    QVERIFY(l_rig.install(FIXTURE_FILE_base_v2));
    for (int i = 0; i < 5; i++) {
        QVERIFY(l_rig.manager->reloadPlugin(QStringLiteral("test.base")));
        QCOMPARE(l_rig.loadedCopies().size(), 1);
    }
    QVERIFY(l_rig.install(FIXTURE_FILE_base_broken));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("load\\(\\) returned false"));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("going back to v2.0.0"));
    QVERIFY(!l_rig.manager->reloadPlugin(QStringLiteral("test.base")));
    QCOMPARE(l_rig.loadedCopies().size(), 1);
    QCOMPARE(l_rig.runningCode(), QStringLiteral("base_v2 start 1"));
}

void tst_PluginManager::unloadLeavesNothingOfThePluginInCore()
{
    NativeRig l_rig;
    auto l_packets = std::make_shared<akashi::PacketService>();
    auto l_config = std::make_shared<akashi::ConfigStore>(l_rig.dir.filePath(QStringLiteral("config")));
    QVERIFY(l_rig.services.registerService(l_packets));
    QVERIFY(l_rig.services.registerService(l_config));
    QVERIFY(l_rig.install(FIXTURE_FILE_base_v1));
    QVERIFY(l_rig.manager->startPlugins());

    // A string literal from the plugin's code, kept the way core keeps the
    // strings in its log queue.
    const QString l_literal = l_rig.commands->spec(QStringLiteral("test.base"))->name;
    QVERIFY(l_packets->handlers().handler(QStringLiteral("FX")));
    QVERIFY(l_packets->codecs().resolve({}).codecFor(QStringLiteral("FX")));
    QCOMPARE(l_config->value(QStringLiteral("plugins/test.base"), QStringLiteral("number")).toInt(), 5);

    QVERIFY(l_rig.manager->unloadPlugin(QStringLiteral("test.base")));
    QCOMPARE(l_rig.loadedCopies(), QStringList());

    // Each of these would run or read the plugin's code if it were left.
    QCOMPARE(l_literal, QStringLiteral("test.base"));
    QVERIFY(!l_packets->handlers().handler(QStringLiteral("FX")));
    QVERIFY(!l_packets->codecs().resolve({}).codecFor(QStringLiteral("FX")));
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
    QVERIFY(l_rig.manager->startPlugins());

    const std::shared_ptr<akashi::IService> l_held = l_rig.services.find(QStringLiteral("test.service"));
    QVERIFY(l_held);
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("stays in memory.*its service test.service"));
    QVERIFY(l_rig.manager->unloadPlugin(QStringLiteral("test.base")));

    QCOMPARE(l_rig.loadedCopies().size(), 1);
    QCOMPARE(l_held->serviceId(), QStringLiteral("test.service"));
}

void tst_PluginManager::codeStaysWhenATypeWasRegistered()
{
    NativeRig l_rig;
    QVERIFY(l_rig.install(FIXTURE_FILE_typed));
    QVERIFY(l_rig.manager->startPlugins());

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
    "dependencies": ["akashi.other"],
    "services": ["akashi.commands"],
    "about": "The greeter, by example."
}
--]]
print("hi")
)");

    const auto l_info = akashi::PluginManager::parseScriptHeader(l_path);
    QVERIFY(l_info.has_value());
    QCOMPARE(l_info->id, QStringLiteral("akashi.greeter"));
    QCOMPARE(l_info->version.toString(), QStringLiteral("2.3.4"));
    QCOMPARE(l_info->runtime, QStringLiteral("lua"));
    QCOMPARE(l_info->entry_path, l_path);
    // The host dependency is added in front of the declared ones.
    QCOMPARE(l_info->dependencies, QStringList({"akashi.lua-host", "akashi.other"}));
    QCOMPARE(l_info->services, QStringList({"akashi.commands"}));
    QCOMPARE(l_info->about, QStringLiteral("The greeter, by example."));
}

void tst_PluginManager::headerDefaultsEverythingButTheMarker()
{
    QTemporaryDir l_tmp;
    const QString l_path = writeScript(l_tmp, "tiny.lua", "--[[ akashi-plugin {} ]]\n");

    const auto l_info = akashi::PluginManager::parseScriptHeader(l_path);
    QVERIFY(l_info.has_value());
    QCOMPARE(l_info->id, QStringLiteral("tiny"));
    QCOMPARE(l_info->version.toString(), QStringLiteral("1.0.0"));
    QCOMPARE(l_info->dependencies, QStringList({"akashi.lua-host"}));
    QVERIFY(l_info->services.isEmpty());
}

void tst_PluginManager::headerInfersRuntimeFromExtension()
{
    QTemporaryDir l_tmp;
    const QString l_path = writeScript(l_tmp, "tiny.py", "\"\"\"akashi-plugin {}\"\"\"\n");

    const auto l_info = akashi::PluginManager::parseScriptHeader(l_path);
    QVERIFY(l_info.has_value());
    QCOMPARE(l_info->runtime, QStringLiteral("python"));
    QCOMPARE(l_info->dependencies, QStringList({"akashi.python-host"}));
}

void tst_PluginManager::headerKeepsExplicitDependencies()
{
    QTemporaryDir l_tmp;
    const QString l_path = writeScript(l_tmp, "explicit.lua",
                                       R"(--[[ akashi-plugin {"dependencies": ["akashi.lua-host"]} ]])");

    const auto l_info = akashi::PluginManager::parseScriptHeader(l_path);
    QVERIFY(l_info.has_value());
    // A declared host dependency is not doubled.
    QCOMPARE(l_info->dependencies, QStringList({"akashi.lua-host"}));
}

void tst_PluginManager::headerSurvivesNestedBraces()
{
    QTemporaryDir l_tmp;
    const QString l_path = writeScript(l_tmp, "nested.lua",
                                       R"(--[[ akashi-plugin {"id": "akashi.nested", "extras": {"depth": {"more": 1}}} ]])");

    const auto l_info = akashi::PluginManager::parseScriptHeader(l_path);
    QVERIFY(l_info.has_value());
    QCOMPARE(l_info->id, QStringLiteral("akashi.nested"));
}

void tst_PluginManager::headerRejectsMissingMarker()
{
    QTemporaryDir l_tmp;
    const QString l_path = writeScript(l_tmp, "plain.lua", "print(\"just a script\")\n");

    QVERIFY(!akashi::PluginManager::parseScriptHeader(l_path).has_value());
}

void tst_PluginManager::headerRejectsBadJson()
{
    QTemporaryDir l_tmp;
    const QString l_unclosed = writeScript(l_tmp, "unclosed.lua", "--[[ akashi-plugin { \"id\": \"x\" ]]\n");
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("No declaration object"));
    QVERIFY(!akashi::PluginManager::parseScriptHeader(l_unclosed).has_value());

    const QString l_garbage = writeScript(l_tmp, "garbage.lua", "--[[ akashi-plugin {id: nope,} ]]\n");
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Unreadable declaration header"));
    QVERIFY(!akashi::PluginManager::parseScriptHeader(l_garbage).has_value());
}

void tst_PluginManager::headerRejectsUnknownExtension()
{
    QTemporaryDir l_tmp;
    const QString l_path = writeScript(l_tmp, "mystery.rb", "# akashi-plugin {}\n");

    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("No runtime"));
    QVERIFY(!akashi::PluginManager::parseScriptHeader(l_path).has_value());
}

void tst_PluginManager::discoverySkipsScriptWithoutHost()
{
    QTemporaryDir l_tmp;
    writeScript(l_tmp, "orphan.lua", "--[[ akashi-plugin {\"id\": \"akashi.orphan\"} ]]\n");

    // Hosts do their own scanning; with no host running, nobody reports
    // the file and it never becomes a plugin.
    akashi::PluginManager l_mgr(&m_services, l_tmp.path());
    QVERIFY(l_mgr.startPlugins());
    QVERIFY(!l_mgr.pluginInfo(QStringLiteral("akashi.orphan")).has_value());
}

} // namespace unittests
} // namespace tests

QTEST_GUILESS_MAIN(tests::unittests::tst_PluginManager)

#include "tst_plugin_manager.moc"
