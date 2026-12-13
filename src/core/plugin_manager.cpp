#include "core/plugin_manager.h"

#include "akashi/config_store.h"
#include "akashi/logging_categories.h"
#include "akashi/plugin.h"
#include "akashi/scheduler.h"
#include "akashi/script_plugin_host.h"
#include "akashi/service_registry.h"
#include "core/authenticator_registry.h"
#include "core/command_registry.h"
#include "core/console_menu.h"
#include "core/log_service.h"
#include "core/permission_registry.h"
#include "core/text_filter_registry.h"
#include "proto/packet_service.h"
#include "world/rule_registry.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QPluginLoader>
#include <QTimer>
#include <QUuid>

#include <algorithm>
#include <utility>

#ifdef Q_OS_WIN
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace akashi {

// The loaded library an address belongs to, as an opaque value to compare.
static const void *moduleOf(const void *f_address)
{
#ifdef Q_OS_WIN
    HMODULE l_module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       static_cast<LPCWSTR>(f_address), &l_module);
    return l_module;
#else
    Dl_info l_info;
    return dladdr(f_address, &l_info) ? l_info.dli_fbase : nullptr;
#endif
}

// Reads the plugin.json a native library carries. No id means the file is
// not an akashi plugin.
static std::optional<PluginInfo> readNativeManifest(const QPluginLoader &f_loader, const QString &f_file_path)
{
    const QJsonObject l_md = f_loader.metaData().value(QStringLiteral("MetaData")).toObject();

    PluginInfo l_info;
    l_info.id = l_md.value(QStringLiteral("id")).toString();
    if (l_info.id.isEmpty()) {
        return std::nullopt;
    }
    l_info.file_path = f_file_path;

    const QJsonObject l_ver_obj = l_md.value(QStringLiteral("version")).toObject();
    if (!l_ver_obj.isEmpty()) {
        l_info.version = {l_ver_obj.value(QStringLiteral("major")).toInt(1),
                          l_ver_obj.value(QStringLiteral("minor")).toInt(0),
                          l_ver_obj.value(QStringLiteral("patch")).toInt(0)};
    }
    else {
        const QString l_ver_str = l_md.value(QStringLiteral("version")).toString();
        if (!l_ver_str.isEmpty()) {
            const QStringList l_parts = l_ver_str.split(QLatin1Char('.'));
            l_info.version = {l_parts.value(0).toInt(),
                              l_parts.value(1).toInt(),
                              l_parts.value(2).toInt()};
        }
    }

    const QJsonArray l_deps = l_md.value(QStringLiteral("dependencies")).toArray();
    for (const auto &l_val : l_deps)
        l_info.dependencies.append(l_val.toString());

    const QJsonArray l_svcs = l_md.value(QStringLiteral("services")).toArray();
    for (const auto &l_val : l_svcs)
        l_info.services.append(l_val.toString());

    l_info.about = l_md.value(QStringLiteral("about")).toString();
    return l_info;
}

PluginManager::PluginManager(ServiceRegistry *f_services, const QString &f_plugin_dir,
                             QObject *parent) :
    QObject(parent),
    m_services(f_services),
    m_plugin_dir(f_plugin_dir)
{}

PluginManager::~PluginManager()
{
    shutdownAll();
}

QString PluginManager::serviceId() const { return QStringLiteral("akashi.plugins"); }
ServiceVersion PluginManager::serviceVersion() const { return {1, 0, 0}; }

bool PluginManager::startPlugins(const QStringList &f_allowlist)
{
    m_allowlist = f_allowlist;
    if (!discover(f_allowlist))
        return false;

    m_load_order = topologicalSort();
    if (m_load_order.isEmpty() && !m_plugins.isEmpty())
        return false;

    for (const QString &l_id : std::as_const(m_load_order)) {
        auto it = m_plugins.find(l_id);
        if (it == m_plugins.end())
            continue;

        PluginEntry &l_entry = it.value();

        if (!validateServices(l_entry.info)) {
            qCWarning(akashiPlugins) << "Plugin" << l_id << "skipped: required service not available";
            l_entry.info.state = PluginInfo::State::Failed;
            continue;
        }

        // Time from mapping the binary through the plugin's own load() -
        // where a heavy plugin (an embedded interpreter, say) pays.
        l_entry.info.boot_ms = 0;
        QElapsedTimer l_load_timer;
        l_load_timer.start();

        l_entry.loader = openCopy(l_entry.info.file_path);
        QObject *l_obj = l_entry.loader->instance();
        if (!l_obj) {
            qCWarning(akashiPlugins) << "Plugin" << l_id << "failed to load:" << l_entry.loader->errorString();
            stopNative(l_entry, false);
            l_entry.info.state = PluginInfo::State::Failed;
            continue;
        }

        l_entry.instance = qobject_cast<IPlugin *>(l_obj);
        if (!l_entry.instance) {
            qCWarning(akashiPlugins) << "Plugin" << l_id << "does not implement IPlugin (IID mismatch)";
            stopNative(l_entry, false);
            l_entry.info.state = PluginInfo::State::Failed;
            continue;
        }

        if (!l_entry.instance->load(*m_services)) {
            qCWarning(akashiPlugins) << "Plugin" << l_id << "load() returned false";
            stopNative(l_entry, false);
            l_entry.info.state = PluginInfo::State::Failed;
            continue;
        }

        l_entry.info.boot_ms += l_load_timer.elapsed();
        l_entry.info.state = PluginInfo::State::Loaded;
        qCInfo(akashiPlugins).noquote() << "Loaded" << l_id << "v" + l_entry.info.version.toString();
    }

    for (const QString &l_id : std::as_const(m_load_order)) {
        auto it = m_plugins.find(l_id);
        if (it == m_plugins.end())
            continue;
        PluginEntry &l_entry = it.value();
        if (l_entry.info.state != PluginInfo::State::Loaded)
            continue;

        QElapsedTimer l_init_timer;
        l_init_timer.start();
        if (!l_entry.instance->init(*m_services)) {
            qCWarning(akashiPlugins) << "Plugin" << l_id << "init() returned false";
            stopNative(l_entry);
            l_entry.info.state = PluginInfo::State::Failed;
            continue;
        }

        l_entry.info.boot_ms += l_init_timer.elapsed();
        l_entry.info.state = PluginInfo::State::Initialized;
    }

    for (const QString &l_id : std::as_const(m_load_order)) {
        auto it = m_plugins.find(l_id);
        if (it == m_plugins.end())
            continue;
        PluginEntry &l_entry = it.value();
        if (l_entry.info.state != PluginInfo::State::Initialized)
            continue;

        QElapsedTimer l_start_timer;
        l_start_timer.start();
        l_entry.instance->started(*m_services);
        l_entry.info.boot_ms += l_start_timer.elapsed();
        l_entry.info.state = PluginInfo::State::Started;
        qCInfo(akashiPlugins).noquote() << "Started" << l_id << "v" + l_entry.info.version.toString()
                                        << "(booted in" << l_entry.info.boot_ms << "ms)";
    }

    // The hosts are running now, so they can find their plugin files.
    discoverFromScriptHosts();
    loadDiscoveredScripts();

    reportBootTimes();
    return true;
}

// Asks every registered script host to scan the plugin directory and files
// the reported manifests as discovered plugins. Safe to run repeatedly;
// known ids are left alone.
void PluginManager::discoverFromScriptHosts()
{
    const QStringList l_service_ids = m_services->serviceIds();
    for (const QString &l_service_id : l_service_ids) {
        if (!l_service_id.startsWith(QStringLiteral("akashi.script-host."))) {
            continue;
        }
        auto l_host = m_services->resolve<IScriptPluginHost>(l_service_id);
        if (!l_host) {
            continue;
        }

        const QList<PluginInfo> l_manifests = l_host->discoverScriptPlugins(m_plugin_dir);
        for (const PluginInfo &l_manifest : l_manifests) {
            if (m_plugins.contains(l_manifest.id)) {
                continue;
            }
            if (!m_allowlist.isEmpty() && !m_allowlist.contains(l_manifest.id)) {
                qCInfo(akashiPlugins).noquote() << "Plugin" << l_manifest.id << "not in allowlist, skipping";
                continue;
            }

            PluginEntry l_entry;
            l_entry.info = l_manifest;
            if (l_entry.info.runtime.isEmpty()) {
                l_entry.info.runtime = l_host->runtime();
            }
            m_plugins.insert(l_manifest.id, l_entry);
            qCInfo(akashiPlugins).noquote() << "Discovered" << l_manifest.id << "v" + l_manifest.version.toString() << "(" + l_entry.info.runtime + ")";
        }
    }
}

// Loads discovered script plugins in dependency order: whoever's
// dependencies are all running loads, until nothing moves anymore.
void PluginManager::loadDiscoveredScripts()
{
    bool l_progress = true;
    while (l_progress) {
        l_progress = false;
        const QStringList l_ids = m_plugins.keys();
        for (const QString &l_id : l_ids) {
            PluginEntry &l_entry = m_plugins[l_id];
            if (!l_entry.isScript() || l_entry.info.state != PluginInfo::State::Discovered) {
                continue;
            }
            bool l_ready = true;
            for (const QString &l_dep : l_entry.info.dependencies) {
                auto dep_it = m_plugins.constFind(l_dep);
                if (dep_it == m_plugins.constEnd() || dep_it.value().info.state != PluginInfo::State::Started) {
                    l_ready = false;
                    break;
                }
            }
            if (!l_ready) {
                continue;
            }
            if (loadPlugin(l_id)) {
                l_progress = true;
            }
            else {
                l_entry.info.state = PluginInfo::State::Failed;
            }
        }
    }

    for (auto it = m_plugins.cbegin(); it != m_plugins.cend(); ++it) {
        if (it.value().isScript() && it.value().info.state == PluginInfo::State::Discovered) {
            qCWarning(akashiPlugins) << "Script plugin" << it.key() << "not started: dependencies missing or not running";
        }
    }
}

void PluginManager::shutdownAll()
{
    QStringList l_reverse = m_load_order;
    std::reverse(l_reverse.begin(), l_reverse.end());

    for (const QString &l_id : std::as_const(l_reverse)) {
        auto it = m_plugins.find(l_id);
        if (it == m_plugins.end())
            continue;
        PluginEntry &l_entry = it.value();

        if (l_entry.isScript()) {
            if (!l_entry.isActive())
                continue;
            // Registrations go first: the applied-rule sweep needs the
            // plugin's action factories still known, and after the sweep
            // nothing can call into the interpreter the host closes.
            cleanupPlugin(l_id);
            unloadScriptEntry(l_entry);
            l_entry.info.state = PluginInfo::State::Discovered;
            qCInfo(akashiPlugins).noquote() << "Unloaded" << l_id;
            continue;
        }

        if (!l_entry.instance)
            continue;

        stopNative(l_entry);
        l_entry.info.state = PluginInfo::State::Discovered;
        qCInfo(akashiPlugins).noquote() << "Unloaded" << l_id;
    }

    m_plugins.clear();
    m_load_order.clear();
    unloadStopped();

    // A library that had to stay in memory keeps its file locked on
    // Windows; the next server to start removes it.
    if (!m_run_dir.isEmpty()) {
        m_run_lock.reset();
        QDir(m_run_dir).removeRecursively();
        m_run_dir.clear();
    }
}

bool PluginManager::loadPlugin(const QString &f_id)
{
    auto it = m_plugins.find(f_id);
    if (it == m_plugins.end())
        return false;

    PluginEntry &l_entry = it.value();
    if (l_entry.isActive())
        return false;

    // A script plugin's file may have changed since discovery; the host's
    // fresh manifest decides its dependencies and services. The id stays
    // what it was discovered under.
    if (l_entry.isScript()) {
        auto l_host = m_services->resolve<IScriptPluginHost>(QStringLiteral("akashi.script-host.") + l_entry.info.runtime);
        if (!l_host) {
            return false;
        }
        const QList<PluginInfo> l_manifests = l_host->discoverScriptPlugins(m_plugin_dir);
        bool l_found = false;
        for (const PluginInfo &l_manifest : l_manifests) {
            if (l_manifest.id != l_entry.info.id) {
                continue;
            }
            l_entry.info.version = l_manifest.version;
            l_entry.info.entry_path = l_manifest.entry_path;
            l_entry.info.file_path = l_manifest.file_path;
            l_entry.info.dependencies = l_manifest.dependencies;
            l_entry.info.services = l_manifest.services;
            l_entry.info.about = l_manifest.about;
            l_found = true;
            break;
        }
        if (!l_found) {
            qCWarning(akashiPlugins) << "Script plugin" << f_id << "is no longer reported by its host";
            return false;
        }
    }
    else {
        PluginInfo l_info;
        QPluginLoader *l_loader = openUpdate(l_entry.info, l_info);
        if (!l_loader)
            return false;
        l_entry.info = l_info;
        return startNative(l_entry, l_loader);
    }

    if (!validateServices(l_entry.info))
        return false;

    for (const QString &l_dep : l_entry.info.dependencies) {
        auto dep_it = m_plugins.find(l_dep);
        if (dep_it == m_plugins.end() || dep_it.value().info.state != PluginInfo::State::Started)
            return false;
    }

    QElapsedTimer l_boot_timer;
    l_boot_timer.start();

    if (!loadScriptEntry(l_entry))
        return false;
    l_entry.info.boot_ms = l_boot_timer.elapsed();
    l_entry.info.state = PluginInfo::State::Started;
    if (!m_load_order.contains(f_id))
        m_load_order.append(f_id);
    qCInfo(akashiPlugins).noquote() << "Loaded" << f_id << "v" + l_entry.info.version.toString() << "(" + l_entry.info.runtime + ")"
                                    << "(booted in" << l_entry.info.boot_ms << "ms)";
    Q_EMIT pluginLoaded(f_id);
    return true;
}

// Takes a native plugin from an opened library to running. On failure
// everything it registered is gone again and the entry reads Failed.
bool PluginManager::startNative(PluginEntry &f_entry, QPluginLoader *f_loader)
{
    const QString l_id = f_entry.info.id;
    QElapsedTimer l_boot_timer;
    l_boot_timer.start();

    f_entry.loader = f_loader;
    f_entry.instance = qobject_cast<IPlugin *>(f_loader->instance());
    if (!f_entry.instance) {
        qCWarning(akashiPlugins) << "Plugin" << l_id << "failed to load:" << f_loader->errorString();
        stopNative(f_entry, false);
        f_entry.info.state = PluginInfo::State::Failed;
        return false;
    }

    if (!f_entry.instance->load(*m_services)) {
        qCWarning(akashiPlugins) << "Plugin" << l_id << "load() returned false";
        stopNative(f_entry, false);
        f_entry.info.state = PluginInfo::State::Failed;
        return false;
    }
    f_entry.info.state = PluginInfo::State::Loaded;

    if (!f_entry.instance->init(*m_services)) {
        qCWarning(akashiPlugins) << "Plugin" << l_id << "init() returned false";
        stopNative(f_entry);
        f_entry.info.state = PluginInfo::State::Failed;
        return false;
    }
    f_entry.info.state = PluginInfo::State::Initialized;

    f_entry.instance->started(*m_services);
    f_entry.info.boot_ms = l_boot_timer.elapsed();
    f_entry.info.state = PluginInfo::State::Started;

    if (!m_load_order.contains(l_id))
        m_load_order.append(l_id);

    qCInfo(akashiPlugins).noquote() << "Loaded" << l_id << "v" + f_entry.info.version.toString()
                                    << "(booted in" << f_entry.info.boot_ms << "ms)";

    // The plugin may be a script host with plugin files of its own; they
    // become visible now and load with /plugin load. Comes last: new
    // entries can move f_entry.
    discoverFromScriptHosts();
    Q_EMIT pluginLoaded(l_id);
    return true;
}

// Ends a native plugin: everything it registered goes, then its object,
// then - shortly after - its code. Also for a plugin that never got past
// load(), which may have registered something before it gave up.
void PluginManager::stopNative(PluginEntry &f_entry, bool f_call_shutdown)
{
    QPluginLoader *l_loader = std::exchange(f_entry.loader, nullptr);
    if (!f_entry.instance) {
        // Nothing ran, so nothing can be left.
        m_stopped.append(l_loader);
        QTimer::singleShot(0, this, &PluginManager::unloadStopped);
        return;
    }

    const QString l_id = f_entry.info.id;
    const void *l_module = moduleOf(l_loader->instance()->metaObject());
    const QHash<QString, std::weak_ptr<IService>> l_services = m_services->servicesOwnedBy(l_id);
    if (f_call_shutdown)
        f_entry.instance->shutdown(*m_services);

    const auto l_config = m_services->resolve<ConfigStore>(QStringLiteral("akashi.config"));
    const bool l_owns_format = l_config && l_config->ownsFormat(l_id);
    cleanupPlugin(l_id);
    delete std::exchange(f_entry.instance, nullptr);

    QStringList l_leftovers = leftoversOf(l_module, l_services);
    if (l_owns_format)
        l_leftovers.append(QStringLiteral("a config file format it registered with Qt"));
    if (!l_leftovers.isEmpty()) {
        // Destroying the loader without unload() leaves the library alone.
        qCWarning(akashiPlugins).noquote() << "Plugin" << l_id << "stopped, but its code stays in memory until the server restarts. Still in use:" << l_leftovers.join(QStringLiteral(", "));
        delete l_loader;
        return;
    }
    m_stopped.append(l_loader);
    QTimer::singleShot(0, this, &PluginManager::unloadStopped);
}

// What still points into a stopped plugin's library, as far as that can be
// told from outside.
QStringList PluginManager::leftoversOf(const void *f_module, const QHash<QString, std::weak_ptr<IService>> &f_services) const
{
    QStringList l_leftovers;
    for (auto it = f_services.cbegin(); it != f_services.cend(); ++it) {
        if (!it.value().expired())
            l_leftovers.append(QStringLiteral("its service ") + it.key());
    }
    // Registered types are numbered without gaps from User or User + 1 on.
    for (int l_type = QMetaType::User; l_type == QMetaType::User || QMetaType::isRegistered(l_type); ++l_type) {
        if (!QMetaType::isRegistered(l_type))
            continue;
        const QMetaType l_meta_type(l_type);
        if (moduleOf(l_meta_type.iface()) == f_module)
            l_leftovers.append(QStringLiteral("the type ") + QString::fromUtf8(l_meta_type.name()) + QStringLiteral(" it registered with Qt"));
    }
    return l_leftovers;
}

void PluginManager::unloadStopped()
{
    const QList<QPluginLoader *> l_stopped = std::exchange(m_stopped, {});
    for (QPluginLoader *l_loader : l_stopped) {
        if (l_loader->isLoaded() && !l_loader->unload())
            qCWarning(akashiPlugins).noquote() << "A stopped plugin could not be unloaded:" << l_loader->errorString();
        delete l_loader;
    }
}

// Picks the directory this server runs its plugin copies from, and removes
// the ones earlier servers left behind.
void PluginManager::prepareRunDirectory()
{
    if (!m_run_dir.isEmpty())
        return;

    const QDir l_base(m_plugin_dir + QStringLiteral("/.running"));
    const QStringList l_leftovers = l_base.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &l_name : l_leftovers) {
        const QString l_path = l_base.absoluteFilePath(l_name);
        QLockFile l_lock(l_path + QStringLiteral("/lock"));
        l_lock.setStaleLockTime(0);
        if (l_lock.tryLock(0)) {
            l_lock.unlock();
            QDir(l_path).removeRecursively();
        }
    }

    const QString l_path = l_base.absoluteFilePath(QUuid::createUuid().toString(QUuid::Id128));
    if (!QDir().mkpath(l_path)) {
        qCWarning(akashiPlugins) << "Cannot create" << l_path << "- plugins run from their installed files, so each has to be unloaded before its file is replaced";
        return;
    }
    m_run_dir = l_path;
    m_run_lock = std::make_unique<QLockFile>(l_path + QStringLiteral("/lock"));
    m_run_lock->setStaleLockTime(0);
    m_run_lock->tryLock(0);
}

// Opens a fresh copy of a native library. When no copy can be made the
// installed file itself is opened: the plugin runs, but /plugin reload
// cannot update it.
QPluginLoader *PluginManager::openCopy(const QString &f_source)
{
    prepareRunDirectory();

    QString l_path = f_source;
    if (!m_run_dir.isEmpty()) {
        // A folder per copy keeps the library's own file name.
        const QString l_dir = m_run_dir + QLatin1Char('/') + QString::number(++m_copy_count);
        const QString l_copy = l_dir + QLatin1Char('/') + QFileInfo(f_source).fileName();
        if (QDir().mkpath(l_dir) && QFile::copy(f_source, l_copy))
            l_path = l_copy;
        else
            qCWarning(akashiPlugins) << "Cannot copy" << f_source << "to" << l_copy << "- using the installed file";
    }

    // By default Qt keeps plugin libraries in memory even after unload().
    // The hint only goes away when it is cleared before the file is set.
    auto l_loader = new QPluginLoader(this);
    l_loader->setLoadHints({});
    l_loader->setFileName(l_path);
    return l_loader;
}

// Opens the installed file of a known plugin and checks that it could run
// right now, without starting it. Returns null and says why when it cannot.
QPluginLoader *PluginManager::openUpdate(const PluginInfo &f_current, PluginInfo &f_out)
{
    std::unique_ptr<QPluginLoader> l_loader(openCopy(f_current.file_path));

    const auto l_info = readNativeManifest(*l_loader, f_current.file_path);
    if (!l_info) {
        qCWarning(akashiPlugins) << "Refused" << f_current.file_path << "- it is missing or not a plugin:" << l_loader->errorString();
        return nullptr;
    }
    if (l_info->id != f_current.id) {
        qCWarning(akashiPlugins) << "Refused" << f_current.file_path << "- it holds plugin" << l_info->id << "instead of" << f_current.id;
        return nullptr;
    }
    const QString l_iid = l_loader->metaData().value(QStringLiteral("IID")).toString();
    if (l_iid != QLatin1String(AkashiPlugin_iid)) {
        qCWarning(akashiPlugins) << "Refused" << f_current.id << "- it was built for" << l_iid << "but this server runs" << AkashiPlugin_iid;
        return nullptr;
    }
    if (!validateServices(*l_info))
        return nullptr;

    // Its own dependents stop and restart around an update, so they cannot
    // be what it waits for.
    const QStringList l_dependents = runningDependentsOf(f_current.id);
    for (const QString &l_dep : l_info->dependencies) {
        const auto dep_it = m_plugins.constFind(l_dep);
        if (dep_it == m_plugins.constEnd() || dep_it.value().info.state != PluginInfo::State::Started) {
            qCWarning(akashiPlugins) << "Refused" << f_current.id << "- it depends on" << l_dep << "which is not running";
            return nullptr;
        }
        if (l_dep == f_current.id || l_dependents.contains(l_dep)) {
            qCWarning(akashiPlugins) << "Refused" << f_current.id << "- it depends on" << l_dep << "which depends on it";
            return nullptr;
        }
    }

    // Loading the code finds missing libraries and symbols while the old
    // version still runs.
    if (!l_loader->load()) {
        qCWarning(akashiPlugins) << "Refused" << f_current.id << "- it does not load:" << l_loader->errorString();
        return nullptr;
    }

    f_out = *l_info;
    return l_loader.release();
}

// Logs how long the started plugins took to boot, slowest first, so an
// operator can see at a glance which plugins weigh on startup.
void PluginManager::reportBootTimes()
{
    QList<std::pair<QString, qint64>> l_booted;
    qint64 l_total = 0;
    for (auto it = m_plugins.constBegin(); it != m_plugins.constEnd(); ++it) {
        if (it.value().info.state == PluginInfo::State::Started) {
            l_booted.append({it.key(), it.value().info.boot_ms});
            l_total += it.value().info.boot_ms;
        }
    }
    if (l_booted.isEmpty())
        return;

    std::sort(l_booted.begin(), l_booted.end(), [](const auto &a, const auto &b) {
        return a.second > b.second;
    });

    QStringList l_slowest;
    for (int i = 0; i < l_booted.size() && i < 3; ++i)
        l_slowest.append(l_booted[i].first + QStringLiteral(" ") + QString::number(l_booted[i].second) + QStringLiteral(" ms"));

    qCInfo(akashiPlugins).noquote() << "Booted" << l_booted.size() << "plugins in" << l_total << "ms; slowest:"
                                    << l_slowest.join(QStringLiteral(", "));
}

bool PluginManager::unloadPlugin(const QString &f_id, bool f_cascade)
{
    auto it = m_plugins.find(f_id);
    if (it == m_plugins.end() || !it.value().isActive())
        return false;

    QStringList l_dependents = dependentsOf(f_id);
    if (!l_dependents.isEmpty()) {
        if (!f_cascade)
            return false;

        for (const QString &l_dep : l_dependents) {
            if (!unloadPlugin(l_dep, true))
                return false;
        }
    }

    PluginEntry &l_entry = it.value();
    if (l_entry.isScript()) {
        // Registrations go first: the applied-rule sweep needs the plugin's
        // action factories still known, and after the sweep nothing can
        // call into the interpreter the host closes.
        cleanupPlugin(f_id);
        unloadScriptEntry(l_entry);
        l_entry.info.state = PluginInfo::State::Discovered;
        m_load_order.removeOne(f_id);
        qCInfo(akashiPlugins).noquote() << "Unloaded" << f_id;
        return true;
    }

    stopNative(l_entry);
    l_entry.info.state = PluginInfo::State::Discovered;
    m_load_order.removeOne(f_id);

    qCInfo(akashiPlugins).noquote() << "Unloaded" << f_id;
    return true;
}

bool PluginManager::reloadPlugin(const QString &f_id)
{
    auto it = m_plugins.find(f_id);
    if (it == m_plugins.end())
        return false;

    if (!it.value().isActive())
        return loadPlugin(f_id);
    if (!it.value().isScript())
        return reloadNative(f_id);

    const QStringList l_dependents = runningDependentsOf(f_id);
    if (!unloadPlugin(f_id, true) || !loadPlugin(f_id))
        return false;
    restartPlugins(l_dependents);
    return true;
}

bool PluginManager::reloadNative(const QString &f_id)
{
    const PluginInfo l_old_info = m_plugins[f_id].info;
    const QString l_old_file = m_plugins[f_id].loader->fileName();
    if (l_old_file == l_old_info.file_path) {
        qCWarning(akashiPlugins) << "Refused to reload" << f_id << "- it runs from its installed file; unload it, replace the file, then load it";
        return false;
    }

    PluginInfo l_new_info;
    QPluginLoader *l_new_loader = openUpdate(l_old_info, l_new_info);
    if (!l_new_loader)
        return false;

    const QStringList l_dependents = runningDependentsOf(f_id);
    if (!unloadPlugin(f_id, true)) {
        l_new_loader->unload();
        delete l_new_loader;
        return false;
    }

    m_plugins[f_id].info = l_new_info;
    const bool l_updated = startNative(m_plugins[f_id], l_new_loader);
    if (!l_updated) {
        qCWarning(akashiPlugins).noquote() << "Plugin" << f_id << "v" + l_new_info.version.toString()
                                           << "did not start; going back to v" + l_old_info.version.toString();
        m_plugins[f_id].info = l_old_info;
        // A copy of the old copy: the stopped library is still in memory
        // for a moment, and its path would hand out that one again.
        if (!startNative(m_plugins[f_id], openCopy(l_old_file))) {
            qCCritical(akashiPlugins) << "Plugin" << f_id << "is off: neither the new nor the old version starts";
            return false;
        }
    }
    restartPlugins(l_dependents);
    return l_updated;
}

// Every running plugin that needs f_id, directly or through another one,
// in the order they started.
QStringList PluginManager::runningDependentsOf(const QString &f_id) const
{
    QStringList l_found = dependentsOf(f_id);
    for (int i = 0; i < l_found.size(); ++i) {
        const QStringList l_next = dependentsOf(l_found.at(i));
        for (const QString &l_id : l_next) {
            if (l_id != f_id && !l_found.contains(l_id))
                l_found.append(l_id);
        }
    }

    QStringList l_ordered;
    for (const QString &l_id : m_load_order) {
        if (l_found.contains(l_id))
            l_ordered.append(l_id);
    }
    return l_ordered;
}

void PluginManager::restartPlugins(const QStringList &f_ids)
{
    for (const QString &l_id : f_ids) {
        if (!loadPlugin(l_id))
            qCWarning(akashiPlugins) << "Plugin" << l_id << "stopped for an update and did not start again";
    }
}

QList<PluginInfo> PluginManager::plugins() const
{
    QList<PluginInfo> l_result;
    l_result.reserve(m_plugins.size());
    for (auto it = m_plugins.cbegin(); it != m_plugins.cend(); ++it)
        l_result.append(it.value().info);
    return l_result;
}

std::optional<PluginInfo> PluginManager::pluginInfo(const QString &f_id) const
{
    auto it = m_plugins.find(f_id);
    if (it == m_plugins.end())
        return std::nullopt;
    return it.value().info;
}

void PluginManager::registerAbout(const QString &f_plugin_id, const QString &f_text)
{
    auto it = m_plugins.find(f_plugin_id);
    if (it == m_plugins.end() || f_text.isEmpty()) {
        qCWarning(akashiPlugins) << "Refused about text for" << f_plugin_id << "- no such plugin or empty text";
        return;
    }
    it.value().info.about = f_text;
}

QMap<QString, QString> PluginManager::abouts() const
{
    QMap<QString, QString> l_abouts;
    for (auto it = m_plugins.cbegin(); it != m_plugins.cend(); ++it) {
        if (it.value().isActive() && !it.value().info.about.isEmpty())
            l_abouts.insert(it.key(), it.value().info.about);
    }
    return l_abouts;
}

bool PluginManager::discover(const QStringList &f_allowlist)
{
    QDir l_dir(m_plugin_dir);
    if (!l_dir.exists()) {
        qCInfo(akashiPlugins).noquote() << "Plugin directory does not exist:" << m_plugin_dir;
        return true;
    }

    QStringList l_filters;
#ifdef Q_OS_WIN
    l_filters << QStringLiteral("*.dll");
#elif defined(Q_OS_MACOS)
    l_filters << QStringLiteral("*.dylib");
#else
    l_filters << QStringLiteral("*.so");
#endif

    const QStringList l_files = l_dir.entryList(l_filters, QDir::Files);
    for (const QString &l_file : l_files) {
        const QString l_path = l_dir.absoluteFilePath(l_file);
        const QPluginLoader l_loader(l_path);
        const auto l_info = readNativeManifest(l_loader, l_path);
        if (!l_info) {
            qCWarning(akashiPlugins) << "No plugin id in the metadata of" << l_file;
            continue;
        }

        if (!f_allowlist.isEmpty() && !f_allowlist.contains(l_info->id)) {
            qCInfo(akashiPlugins).noquote() << "Plugin" << l_info->id << "not in allowlist, skipping";
            continue;
        }

        if (m_plugins.contains(l_info->id)) {
            qCWarning(akashiPlugins) << "Duplicate plugin id" << l_info->id << "in" << l_file;
            continue;
        }

        PluginEntry l_entry;
        l_entry.info = *l_info;
        m_plugins.insert(l_info->id, l_entry);
        qCInfo(akashiPlugins).noquote() << "Discovered" << l_info->id << "v" + l_info->version.toString();
    }

    return true;
}

std::optional<PluginInfo> PluginManager::parseScriptHeader(const QString &f_file_path)
{
    QFile l_file(f_file_path);
    if (!l_file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return std::nullopt;
    }
    // The declaration header must sit near the top of the file.
    const QString l_head = QString::fromUtf8(l_file.read(4096));
    const int l_marker = l_head.indexOf(QStringLiteral("akashi-plugin"));
    if (l_marker < 0) {
        // Not a plugin, just a script somebody parked here.
        return std::nullopt;
    }

    // The JSON object after the marker, with matched braces so nested
    // objects survive.
    const int l_open = l_head.indexOf(QLatin1Char('{'), l_marker);
    int l_close = -1;
    int l_depth = 0;
    for (int i = l_open; l_open >= 0 && i < l_head.size(); i++) {
        if (l_head[i] == QLatin1Char('{')) {
            l_depth++;
        }
        else if (l_head[i] == QLatin1Char('}')) {
            if (--l_depth == 0) {
                l_close = i;
                break;
            }
        }
    }
    if (l_close < 0) {
        qCWarning(akashiPlugins) << "No declaration object after the akashi-plugin marker in" << f_file_path;
        return std::nullopt;
    }

    QJsonParseError l_error;
    const QJsonDocument l_doc = QJsonDocument::fromJson(l_head.mid(l_open, l_close - l_open + 1).toUtf8(), &l_error);
    if (l_error.error != QJsonParseError::NoError || !l_doc.isObject()) {
        qCWarning(akashiPlugins) << "Unreadable declaration header in" << f_file_path << ":" << l_error.errorString();
        return std::nullopt;
    }
    const QJsonObject l_md = l_doc.object();

    const QFileInfo l_file_info(f_file_path);
    QString l_runtime = l_md.value(QStringLiteral("runtime")).toString();
    if (l_runtime.isEmpty()) {
        const QString l_suffix = l_file_info.suffix().toLower();
        l_runtime = l_suffix == QStringLiteral("py")    ? QStringLiteral("python")
                    : l_suffix == QStringLiteral("lua") ? QStringLiteral("lua")
                                                        : QString();
    }
    if (l_runtime.isEmpty()) {
        qCWarning(akashiPlugins) << "No runtime for script plugin" << f_file_path;
        return std::nullopt;
    }

    // Everything but the marker itself has a sensible default, so the
    // smallest plugin is one script file with a one-line header.
    PluginInfo l_info;
    l_info.id = l_md.value(QStringLiteral("id")).toString();
    if (l_info.id.isEmpty()) {
        l_info.id = l_file_info.completeBaseName();
    }
    l_info.file_path = f_file_path;
    l_info.entry_path = f_file_path;
    l_info.runtime = l_runtime;
    l_info.version = {1, 0, 0};
    const QString l_ver_str = l_md.value(QStringLiteral("version")).toString();
    if (!l_ver_str.isEmpty()) {
        const QStringList l_parts = l_ver_str.split(QLatin1Char('.'));
        l_info.version = {l_parts.value(0).toInt(), l_parts.value(1).toInt(), l_parts.value(2).toInt()};
    }

    const QJsonArray l_deps = l_md.value(QStringLiteral("dependencies")).toArray();
    for (const auto &l_val : l_deps) {
        l_info.dependencies.append(l_val.toString());
    }
    // The matching host is always a dependency; authors never write it out.
    const QString l_host_id = QStringLiteral("akashi.") + l_runtime + QStringLiteral("-host");
    if (!l_info.dependencies.contains(l_host_id)) {
        l_info.dependencies.prepend(l_host_id);
    }

    const QJsonArray l_svcs = l_md.value(QStringLiteral("services")).toArray();
    for (const auto &l_val : l_svcs) {
        l_info.services.append(l_val.toString());
    }

    l_info.about = l_md.value(QStringLiteral("about")).toString();

    return l_info;
}

bool PluginManager::loadScriptEntry(PluginEntry &f_entry)
{
    auto l_host = m_services->resolve<IScriptPluginHost>(QStringLiteral("akashi.script-host.") + f_entry.info.runtime);
    if (!l_host) {
        qCWarning(akashiPlugins) << "Script plugin" << f_entry.info.id << "has no running host for runtime" << f_entry.info.runtime;
        return false;
    }
    return l_host->loadScriptPlugin(f_entry.info.id, f_entry.info.entry_path);
}

void PluginManager::unloadScriptEntry(PluginEntry &f_entry)
{
    auto l_host = m_services->resolve<IScriptPluginHost>(QStringLiteral("akashi.script-host.") + f_entry.info.runtime);
    if (l_host) {
        l_host->unloadScriptPlugin(f_entry.info.id);
    }
}

QStringList PluginManager::topologicalSort() const
{
    QHash<QString, int> l_in_degree;
    QHash<QString, QStringList> l_adjacency;

    for (auto it = m_plugins.cbegin(); it != m_plugins.cend(); ++it) {
        const QString &l_id = it.key();
        l_in_degree[l_id] = 0;
        l_adjacency[l_id] = {};
    }

    for (auto it = m_plugins.cbegin(); it != m_plugins.cend(); ++it) {
        const QString &l_id = it.key();
        for (const QString &l_dep : it.value().info.dependencies) {
            if (!m_plugins.contains(l_dep)) {
                qCWarning(akashiPlugins) << "Plugin" << l_id << "depends on missing plugin" << l_dep << "- skipping";
                return {};
            }
            l_adjacency[l_dep].append(l_id);
            l_in_degree[l_id]++;
        }
    }

    QStringList l_queue;
    for (auto it = l_in_degree.cbegin(); it != l_in_degree.cend(); ++it) {
        if (it.value() == 0)
            l_queue.append(it.key());
    }
    l_queue.sort();

    QStringList l_result;
    while (!l_queue.isEmpty()) {
        QString l_current = l_queue.takeFirst();
        l_result.append(l_current);

        QStringList l_next_candidates;
        for (const QString &l_neighbor : std::as_const(l_adjacency[l_current])) {
            l_in_degree[l_neighbor]--;
            if (l_in_degree[l_neighbor] == 0)
                l_next_candidates.append(l_neighbor);
        }
        l_next_candidates.sort();
        l_queue.append(l_next_candidates);
    }

    if (l_result.size() != m_plugins.size()) {
        qCCritical(akashiPlugins) << "Circular dependency detected among plugins";
        return {};
    }

    return l_result;
}

bool PluginManager::validateServices(const PluginInfo &f_info) const
{
    for (const QString &l_svc : f_info.services) {
        if (!m_services->isAvailable(l_svc)) {
            qCWarning(akashiPlugins) << "Plugin" << f_info.id << "requires service" << l_svc << "which is not available";
            return false;
        }
    }
    return true;
}

void PluginManager::cleanupPlugin(const QString &f_id)
{
    // Listeners sweep the plugin's applied rules while the registry still
    // knows which actions the plugin owned.
    Q_EMIT pluginAboutToUnload(f_id);

    m_services->unregisterServicesOwnedBy(f_id);

    auto l_commands = m_services->resolve<CommandRegistry>(QStringLiteral("akashi.commands"));
    if (l_commands)
        l_commands->unregisterAll(f_id);

    auto l_filters = m_services->resolve<TextFilterRegistry>(QStringLiteral("akashi.textfilters"));
    if (l_filters)
        l_filters->unregisterAll(f_id);

    auto l_authenticators = m_services->resolve<AuthenticatorRegistry>(QStringLiteral("akashi.auth"));
    if (l_authenticators)
        l_authenticators->unregisterAll(f_id);

    auto l_permissions = m_services->resolve<PermissionRegistry>(QStringLiteral("akashi.permissions"));
    if (l_permissions) {
        l_permissions->unregisterAllPermissions(f_id);
        l_permissions->removeGrantsByOwner(f_id);
        l_permissions->unregisterAllGrantSources(f_id);
        l_permissions->unregisterAllSanctionMasks(f_id);
    }

    auto l_log = m_services->resolve<LogService>(QStringLiteral("akashi.log"));
    if (l_log)
        l_log->unregisterAll(f_id);

    auto l_rules = m_services->resolve<RuleRegistry>(QStringLiteral("akashi.rules"));
    if (l_rules) {
        l_rules->unregisterActions(f_id);
        l_rules->unregisterObservers(f_id);
    }

    auto l_console = m_services->resolve<ConsoleMenu>(QStringLiteral("akashi.console"));
    if (l_console)
        l_console->unregisterAll(f_id);

    auto l_scheduler = m_services->resolve<Scheduler>(QStringLiteral("akashi.scheduler"));
    if (l_scheduler)
        l_scheduler->cancelAll(f_id);

    auto l_packets = m_services->resolve<PacketService>(QStringLiteral("akashi.packets"));
    if (l_packets) {
        l_packets->outboundInterceptors().unregisterAll(f_id);
        l_packets->handlers().unregisterAll(f_id);
        l_packets->codecs().unregisterAll(f_id);
    }

    auto l_config = m_services->resolve<ConfigStore>(QStringLiteral("akashi.config"));
    if (l_config)
        l_config->forgetPlugin(f_id);

    Q_EMIT pluginRegistrationsRemoved(f_id);
}

QStringList PluginManager::dependentsOf(const QString &f_id) const
{
    QStringList l_result;
    for (auto it = m_plugins.cbegin(); it != m_plugins.cend(); ++it) {
        if (it.value().isActive() && it.value().info.dependencies.contains(f_id))
            l_result.append(it.key());
    }
    l_result.sort();
    return l_result;
}

} // namespace akashi
