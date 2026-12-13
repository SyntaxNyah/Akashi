#include "core/plugin_manager.h"

#include "akashi/logging_categories.h"
#include "akashi/plugin.h"
#include "akashi/script_host.h"
#include "core/service_registry.h"
#include "settings/config_store.h"

#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QLockFile>
#include <QPluginLoader>
#include <QRegularExpression>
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
static std::optional<PluginInfo> readNativeInfo(const QPluginLoader &f_loader, const QString &f_file_path)
{
    const QJsonObject l_fields = f_loader.metaData().value(QStringLiteral("MetaData")).toObject();
    if (l_fields.value(QStringLiteral("id")).toString().isEmpty()) {
        return std::nullopt;
    }
    return readPluginFields(l_fields, f_file_path);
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
QString PluginManager::lastError() const { return m_last_error; }
ScriptHostRegistry &PluginManager::scriptHosts() { return m_script_hosts; }

// --- Finding plugins ---

void PluginManager::startPlugins(const QStringList &f_allowlist)
{
    m_allowlist = f_allowlist;
    findNativePlugins();
    findScripts();
    startAllReady();
    reportBootTimes();
}

void PluginManager::findNativePlugins()
{
    const QDir l_dir(m_plugin_dir);
    if (!l_dir.exists()) {
        qCInfo(akashiPlugins).noquote() << "Plugin directory does not exist:" << m_plugin_dir;
        return;
    }

#ifdef Q_OS_WIN
    const QStringList l_filters{QStringLiteral("*.dll")};
#elif defined(Q_OS_MACOS)
    const QStringList l_filters{QStringLiteral("*.dylib")};
#else
    const QStringList l_filters{QStringLiteral("*.so")};
#endif
    const QStringList l_files = l_dir.entryList(l_filters, QDir::Files);
    for (const QString &l_file : l_files) {
        const QString l_path = l_dir.absoluteFilePath(l_file);
        const auto l_info = readNativeInfo(QPluginLoader(l_path), l_path);
        if (!l_info) {
            qCWarning(akashiPlugins) << "No plugin id in the metadata of" << l_file;
            continue;
        }
        if (m_plugins.contains(l_info->id)) {
            qCWarning(akashiPlugins) << "Duplicate plugin id" << l_info->id << "in" << l_file;
            continue;
        }
        addFound(*l_info);
    }
}

// Asks every running script host for its plugins. Ids already known are
// left alone, so this can run again whenever a host starts.
void PluginManager::findScripts()
{
    const QList<ScriptHost *> l_hosts = m_script_hosts.hosts();
    for (ScriptHost *l_host : l_hosts) {
        const QList<PluginInfo> l_found = l_host->findPlugins(m_plugin_dir);
        for (PluginInfo l_info : l_found) {
            if (!m_plugins.contains(l_info.id)) {
                l_info.runtime = l_host->runtime();
                addFound(l_info);
            }
        }
    }
}

void PluginManager::addFound(const PluginInfo &f_info)
{
    if (!m_allowlist.isEmpty() && !m_allowlist.contains(f_info.id)) {
        qCInfo(akashiPlugins).noquote() << "Plugin" << f_info.id << "not in allowlist, skipping";
        return;
    }
    m_plugins[f_info.id].info = f_info;
    qCInfo(akashiPlugins).noquote() << "Found" << f_info.id << "v" + f_info.version.toString();
}

// --- Checks ---

// What is wrong with a declaration, or nothing.
QString PluginManager::problemWith(const PluginInfo &f_info) const
{
    // The id names the plugin's folder and files, and marks what belongs to
    // it. The server marks its own things with the reserved words, and would
    // lose them when a plugin of that name stops.
    static const QRegularExpression s_id(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9._-]*$"));
    static const QStringList s_reserved = {QStringLiteral("core"), QStringLiteral("config"), QStringLiteral("roles"),
                                           QStringLiteral("command"), QStringLiteral("baseline")};
    if (!s_id.match(f_info.id).hasMatch()) {
        return QStringLiteral("its id may only have letters, digits, dots, dashes and underscores");
    }
    if (s_reserved.contains(f_info.id)) {
        return QStringLiteral("its id is a word the server uses itself");
    }
    const QStringList l_features = PluginContext::features();
    for (const QString &l_feature : f_info.uses) {
        if (!l_features.contains(l_feature)) {
            return QStringLiteral("its \"uses\" list has \"%1\", which this server does not know. Known are %2").arg(l_feature, l_features.join(QStringLiteral(", ")));
        }
    }
    for (const auto &[l_id, l_entry] : m_plugins) {
        if (l_id == f_info.id || !l_entry.isRunning()) {
            continue;
        }
        for (const QString &l_offer : f_info.offers) {
            if (l_entry.info.provides(l_offer)) {
                return QStringLiteral("it offers %1, which %2 already provides").arg(l_offer, l_id);
            }
        }
    }
    return {};
}

// Whether a native library was built for this server, judged by what it
// carries in its file - none of its code has run yet.
QString PluginManager::problemWithInterface(const QJsonObject &f_meta_data, const PluginInfo &f_info) const
{
    const QString l_interface = f_meta_data.value(QStringLiteral("IID")).toString();
    if (l_interface != QLatin1String(AkashiPlugin_iid) && !consumerOf(l_interface)) {
        const QString l_version = l_interface.section(QLatin1Char('/'), 1);
        if (l_version != QLatin1String(AKASHI_SDK_VERSION)) {
            return QStringLiteral("it was built for plugin SDK %1 and this server has %2; rebuild it").arg(l_version, QStringLiteral(AKASHI_SDK_VERSION));
        }
        return QStringLiteral("this server has no use for plugins of the kind %1").arg(l_interface);
    }
    if (f_info.uses.contains(QStringLiteral("internals"))) {
        const QString l_headers = f_meta_data.value(QStringLiteral("akashi_headers")).toArray().at(0).toString();
        if (l_headers != QLatin1String(AKASHI_HEADERS_HASH)) {
            return QStringLiteral("it uses the server's internals and was built against another version of them; rebuild it");
        }
    }
    return {};
}

PluginConsumer *PluginManager::consumerOf(const QString &f_interface) const
{
    if (m_script_hosts.pluginInterface() == f_interface) {
        return const_cast<ScriptHostRegistry *>(&m_script_hosts);
    }
    const QStringList l_service_ids = m_services->serviceIds();
    for (const QString &l_id : l_service_ids) {
        const auto l_consumer = m_services->resolve<PluginConsumer>(l_id);
        if (l_consumer && l_consumer->pluginInterface() == f_interface) {
            return l_consumer.get();
        }
    }
    return nullptr;
}

// The plugin that provides something, a running one if there is any.
QString PluginManager::providerOf(const QString &f_need) const
{
    QString l_found;
    for (const auto &[l_id, l_entry] : m_plugins) {
        if (l_entry.info.provides(f_need) && (l_found.isEmpty() || l_entry.isRunning())) {
            l_found = l_id;
        }
    }
    return l_found;
}

// The first thing the plugin needs that is not running, or nothing.
QString PluginManager::unmetNeed(const PluginInfo &f_info) const
{
    for (const QString &l_need : f_info.needs) {
        const auto l_provider = m_plugins.find(providerOf(l_need));
        if (l_provider != m_plugins.end() && l_provider->second.isRunning()) {
            continue;
        }
        // A host can also be there without a plugin.
        if (f_info.isScript() && l_need == QStringLiteral("script-host.") + f_info.runtime && m_script_hosts.hostFor(f_info.runtime)) {
            continue;
        }
        return l_need;
    }
    return {};
}

// --- Starting ---

QStringList PluginManager::waitingPlugins() const
{
    QStringList l_ids;
    for (const auto &[l_id, l_entry] : m_plugins) {
        if (l_entry.info.state == PluginInfo::State::Stopped) {
            l_ids.append(l_id);
        }
    }
    return l_ids;
}

// Starts whatever has everything it needs, until nothing moves anymore, and
// fails what is left with the reason.
void PluginManager::startAllReady()
{
    for (bool l_moved = true; l_moved;) {
        l_moved = false;
        const QStringList l_ids = waitingPlugins();
        for (const QString &l_id : l_ids) {
            PluginEntry &l_entry = m_plugins.at(l_id);
            if (!unmetNeed(l_entry.info).isEmpty()) {
                continue;
            }
            l_moved = true;
            if (l_entry.info.isScript()) {
                startScript(l_entry);
                continue;
            }
            QString l_error;
            PluginInfo l_info;
            QPluginLoader *l_loader = openNative(l_entry.info, l_info, l_error);
            if (!l_loader) {
                markFailed(l_entry, l_error);
                continue;
            }
            l_entry.info = l_info;
            if (startNative(l_entry, l_loader)) {
                findScripts();
            }
        }
    }

    // What is missing or failed takes down whoever needs it, and no more.
    for (bool l_moved = true; l_moved;) {
        l_moved = false;
        const QStringList l_ids = waitingPlugins();
        for (const QString &l_id : l_ids) {
            PluginEntry &l_entry = m_plugins.at(l_id);
            const QString l_need = unmetNeed(l_entry.info);
            const QString l_provider = providerOf(l_need);
            if (l_provider.isEmpty()) {
                markFailed(l_entry, QStringLiteral("it needs %1, which no plugin here provides").arg(l_need));
                l_moved = true;
            }
            else if (m_plugins.at(l_provider).info.state == PluginInfo::State::Failed) {
                markFailed(l_entry, QStringLiteral("it needs %1, which failed").arg(l_provider));
                l_moved = true;
            }
        }
    }

    // Only plugins that wait for each other are left.
    const QStringList l_ids = waitingPlugins();
    QHash<QString, QString> l_circles;
    for (const QString &l_id : l_ids) {
        l_circles.insert(l_id, circleFrom(l_id));
    }
    for (const QString &l_id : l_ids) {
        markFailed(m_plugins.at(l_id), QStringLiteral("its needs go in a circle: ") + l_circles.value(l_id));
    }
}

// Follows the first unmet need of each plugin until one shows up again.
QString PluginManager::circleFrom(const QString &f_id) const
{
    QStringList l_path{f_id};
    while (true) {
        const QString l_next = providerOf(unmetNeed(m_plugins.at(l_path.last()).info));
        const bool l_closed = l_path.contains(l_next);
        l_path.append(l_next);
        if (l_closed) {
            return l_path.join(QStringLiteral(" -> "));
        }
    }
}

bool PluginManager::loadPlugin(const QString &f_id)
{
    const auto l_it = m_plugins.find(f_id);
    if (l_it == m_plugins.end()) {
        return refuse(f_id, QStringLiteral("there is no plugin with that id"));
    }
    PluginEntry &l_entry = l_it->second;
    if (l_entry.isRunning()) {
        return refuse(f_id, QStringLiteral("it is already running"));
    }

    if (l_entry.info.isScript()) {
        if (!refreshScript(l_entry)) {
            return false;
        }
        const QString l_need = unmetNeed(l_entry.info);
        if (!l_need.isEmpty()) {
            return markFailed(l_entry, QStringLiteral("it needs %1, which is not running").arg(l_need));
        }
        if (!startScript(l_entry)) {
            return false;
        }
    }
    else {
        QString l_error;
        PluginInfo l_info;
        QPluginLoader *l_loader = openNative(l_entry.info, l_info, l_error);
        if (!l_loader) {
            return markFailed(l_entry, l_error);
        }
        l_entry.info = l_info;
        if (!startNative(l_entry, l_loader)) {
            return false;
        }
        // A script host's plugins show up now and start with /plugin load.
        findScripts();
    }
    Q_EMIT pluginLoaded(f_id);
    return true;
}

// Reads a script's header again; its file may have changed. The id stays
// what it was found under.
bool PluginManager::refreshScript(PluginEntry &f_entry)
{
    const QString l_id = f_entry.info.id;
    const QString l_runtime = f_entry.info.runtime;
    ScriptHost *l_host = m_script_hosts.hostFor(l_runtime);
    if (!l_host) {
        return markFailed(f_entry, QStringLiteral("no running plugin understands %1 scripts").arg(l_runtime));
    }
    const QList<PluginInfo> l_found = l_host->findPlugins(m_plugin_dir);
    const auto l_info = std::find_if(l_found.cbegin(), l_found.cend(), [&l_id](const PluginInfo &f_info) { return f_info.id == l_id; });
    if (l_info == l_found.cend()) {
        return markFailed(f_entry, QStringLiteral("its file is gone or has no readable header"));
    }
    f_entry.info = *l_info;
    f_entry.info.runtime = l_runtime;
    return true;
}

bool PluginManager::startScript(PluginEntry &f_entry)
{
    const QString l_problem = problemWith(f_entry.info);
    if (!l_problem.isEmpty()) {
        return markFailed(f_entry, l_problem);
    }
    ScriptHost *l_host = m_script_hosts.hostFor(f_entry.info.runtime);
    if (!l_host) {
        return markFailed(f_entry, QStringLiteral("no running plugin understands %1 scripts").arg(f_entry.info.runtime));
    }

    QElapsedTimer l_boot_timer;
    l_boot_timer.start();
    f_entry.context = std::make_unique<PluginContext>(m_services, f_entry.info);
    if (!l_host->startPlugin(*f_entry.context, f_entry.info.entry_path)) {
        removeRegistrations(f_entry.info.id);
        l_host->stopPlugin(f_entry.info.id);
        f_entry.context.reset();
        return markFailed(f_entry, QStringLiteral("its script did not start; the server log has the error"));
    }
    markStarted(f_entry, l_boot_timer.elapsed());
    return true;
}

// Takes a native plugin from an opened library to running. On failure
// everything it added is gone again.
bool PluginManager::startNative(PluginEntry &f_entry, QPluginLoader *f_loader)
{
    QElapsedTimer l_boot_timer;
    l_boot_timer.start();

    f_entry.loader = f_loader;
    f_entry.instance = f_loader->instance();
    if (!f_entry.instance) {
        const QString l_error = f_loader->errorString();
        stopNative(f_entry, false);
        return markFailed(f_entry, l_error);
    }
    f_entry.context = std::make_unique<PluginContext>(m_services, f_entry.info);

    bool l_started = false;
    if (auto *l_plugin = qobject_cast<Plugin *>(f_entry.instance)) {
        l_started = l_plugin->start(*f_entry.context);
    }
    else {
        f_entry.consumer = consumerOf(f_loader->metaData().value(QStringLiteral("IID")).toString());
        l_started = f_entry.consumer && f_entry.consumer->addPlugin(f_entry.instance, *f_entry.context);
    }
    if (!l_started) {
        stopNative(f_entry, false);
        return markFailed(f_entry, QStringLiteral("it did not start; the server log may say more"));
    }
    markStarted(f_entry, l_boot_timer.elapsed());
    return true;
}

void PluginManager::markStarted(PluginEntry &f_entry, qint64 f_boot_ms)
{
    f_entry.info.boot_ms = f_boot_ms;
    f_entry.info.state = PluginInfo::State::Started;
    f_entry.info.error.clear();
    m_start_order.append(f_entry.info.id);
    qCInfo(akashiPlugins).noquote() << "Started" << f_entry.info.id << "v" + f_entry.info.version.toString()
                                    << "in" << f_boot_ms << "ms";
}

bool PluginManager::markFailed(PluginEntry &f_entry, const QString &f_error)
{
    f_entry.info.state = PluginInfo::State::Failed;
    f_entry.info.error = f_error;
    m_last_error = f_error;
    qCWarning(akashiPlugins).noquote() << "Plugin" << f_entry.info.id << "is not running:" << f_error;
    return false;
}

// Turns down a request without touching the plugin.
bool PluginManager::refuse(const QString &f_id, const QString &f_error)
{
    m_last_error = f_error;
    qCWarning(akashiPlugins).noquote() << "Refused for plugin" << f_id + ":" << f_error;
    return false;
}

// --- Stopping ---

void PluginManager::shutdownAll()
{
    while (!m_start_order.isEmpty()) {
        stopPlugin(m_plugins.at(m_start_order.last()));
    }
    m_plugins.clear();
    unloadStopped();

    // A library that had to stay in memory keeps its file locked on
    // Windows; the next server to start removes it.
    if (!m_run_dir.isEmpty()) {
        m_run_lock.reset();
        QDir(m_run_dir).removeRecursively();
        m_run_dir.clear();
    }
}

bool PluginManager::unloadPlugin(const QString &f_id, bool f_cascade)
{
    const auto l_it = m_plugins.find(f_id);
    if (l_it == m_plugins.end() || !l_it->second.isRunning()) {
        return refuse(f_id, QStringLiteral("it is not running"));
    }

    QStringList l_dependents = runningDependentsOf(f_id);
    if (!l_dependents.isEmpty() && !f_cascade) {
        return refuse(f_id, QStringLiteral("these need it: ") + l_dependents.join(QStringLiteral(", ")));
    }
    std::reverse(l_dependents.begin(), l_dependents.end());
    for (const QString &l_dependent : std::as_const(l_dependents)) {
        stopPlugin(m_plugins.at(l_dependent));
    }
    stopPlugin(l_it->second);
    return true;
}

void PluginManager::stopPlugin(PluginEntry &f_entry)
{
    const QString l_id = f_entry.info.id;
    if (f_entry.info.isScript()) {
        // What it added goes first, so nothing can call into the script the
        // host closes.
        removeRegistrations(l_id);
        if (ScriptHost *l_host = m_script_hosts.hostFor(f_entry.info.runtime)) {
            l_host->stopPlugin(l_id);
        }
        f_entry.context.reset();
    }
    else {
        stopNative(f_entry);
    }
    f_entry.info.state = PluginInfo::State::Stopped;
    m_start_order.removeOne(l_id);
    qCInfo(akashiPlugins).noquote() << "Stopped" << l_id;
}

// Ends a native plugin: everything it added goes, then its object, then -
// shortly after - its code. Also for a plugin whose start failed, which may
// have added something before it gave up.
void PluginManager::stopNative(PluginEntry &f_entry, bool f_call_stop)
{
    QPluginLoader *l_loader = std::exchange(f_entry.loader, nullptr);
    if (!f_entry.instance) {
        // Nothing ran, so nothing can be left.
        m_stopped.append(l_loader);
        QTimer::singleShot(0, this, &PluginManager::unloadStopped);
        return;
    }

    const QString l_id = f_entry.info.id;
    const void *l_module = moduleOf(f_entry.instance->metaObject());
    const QHash<QString, std::weak_ptr<Service>> l_services = m_services->servicesOwnedBy(l_id);
    const auto l_config = m_services->resolve<ConfigStore>(QStringLiteral("akashi.config"));
    const bool l_owns_format = l_config && l_config->ownsFormat(l_id);

    QStringList l_leftovers;
    auto *l_plugin = qobject_cast<Plugin *>(f_entry.instance);
    if (PluginConsumer *l_consumer = std::exchange(f_entry.consumer, nullptr)) {
        l_leftovers = l_consumer->removePlugin(l_id);
    }
    else if (l_plugin && f_call_stop) {
        l_plugin->stop();
    }
    removeRegistrations(l_id);
    delete std::exchange(f_entry.instance, nullptr);
    f_entry.context.reset();

    l_leftovers += leftoversOf(l_module, l_services);
    if (l_owns_format) {
        l_leftovers.append(QStringLiteral("a config file format it registered with Qt"));
    }
    if (!l_leftovers.isEmpty()) {
        // Destroying the loader without unload() leaves the library alone.
        qCWarning(akashiPlugins).noquote() << "Plugin" << l_id << "stopped, but its code stays in memory until the server restarts. Still in use:" << l_leftovers.join(QStringLiteral(", "));
        delete l_loader;
        return;
    }
    m_stopped.append(l_loader);
    QTimer::singleShot(0, this, &PluginManager::unloadStopped);
}

void PluginManager::removeRegistrations(const QString &f_id)
{
    Q_EMIT pluginAboutToUnload(f_id);
    m_services->unregisterEverythingOf(f_id);
    Q_EMIT pluginRegistrationsRemoved(f_id);
}

// Every running plugin that needs f_id, directly or through another one, in
// the order they started.
QStringList PluginManager::runningDependentsOf(const QString &f_id) const
{
    QStringList l_providers{f_id};
    QStringList l_found;
    // Whoever needs a plugin started after it, so one pass finds them all.
    for (const QString &l_id : m_start_order) {
        const QStringList l_needs = m_plugins.at(l_id).info.needs;
        const bool l_depends = l_id != f_id && std::any_of(l_needs.cbegin(), l_needs.cend(), [&](const QString &f_need) {
                                   return std::any_of(l_providers.cbegin(), l_providers.cend(), [&](const QString &f_provider) {
                                       return m_plugins.at(f_provider).info.provides(f_need);
                                   });
                               });
        if (l_depends) {
            l_found.append(l_id);
            l_providers.append(l_id);
        }
    }
    return l_found;
}

// --- Updating ---

bool PluginManager::reloadPlugin(const QString &f_id)
{
    const auto l_it = m_plugins.find(f_id);
    if (l_it == m_plugins.end() || !l_it->second.isRunning()) {
        return loadPlugin(f_id);
    }
    if (!l_it->second.info.isScript()) {
        return reloadNative(l_it->second);
    }

    const QStringList l_dependents = runningDependentsOf(f_id);
    if (!unloadPlugin(f_id, true) || !loadPlugin(f_id)) {
        return false;
    }
    restartPlugins(l_dependents);
    return true;
}

bool PluginManager::reloadNative(PluginEntry &f_entry)
{
    const PluginInfo l_old_info = f_entry.info;
    const QString l_id = l_old_info.id;
    const QString l_old_file = f_entry.loader->fileName();
    if (l_old_file == l_old_info.file_path) {
        return refuse(l_id, QStringLiteral("it runs from its installed file; unload it, replace the file, then load it"));
    }

    QString l_error;
    PluginInfo l_new_info;
    QPluginLoader *l_new_loader = openNative(l_old_info, l_new_info, l_error);
    if (!l_new_loader) {
        return refuse(l_id, l_error);
    }

    const QStringList l_dependents = runningDependentsOf(l_id);
    unloadPlugin(l_id, true);

    f_entry.info = l_new_info;
    const bool l_updated = startNative(f_entry, l_new_loader);
    if (!l_updated) {
        const QString l_new_error = m_last_error;
        qCWarning(akashiPlugins).noquote() << "Plugin" << l_id << "v" + l_new_info.version.toString()
                                           << "did not start; going back to v" + l_old_info.version.toString();
        f_entry.info = l_old_info;
        // A copy of the old copy: the stopped library is still in memory
        // for a moment, and its path would hand out that one again.
        if (!startNative(f_entry, openCopy(l_old_file))) {
            qCCritical(akashiPlugins) << "Plugin" << l_id << "is off: neither the new nor the old version starts";
            return false;
        }
        m_last_error = l_new_error;
    }
    Q_EMIT pluginLoaded(l_id);
    restartPlugins(l_dependents);
    return l_updated;
}

void PluginManager::restartPlugins(const QStringList &f_ids)
{
    const QString l_error = m_last_error;
    for (const QString &l_id : f_ids) {
        if (!loadPlugin(l_id)) {
            qCWarning(akashiPlugins) << "Plugin" << l_id << "stopped for an update and did not start again";
        }
    }
    m_last_error = l_error;
}

// Opens the installed file of a known plugin and checks that it could run
// right now, without starting it. Returns null and the reason when not.
QPluginLoader *PluginManager::openNative(const PluginInfo &f_current, PluginInfo &f_out, QString &f_error)
{
    std::unique_ptr<QPluginLoader> l_loader(openCopy(f_current.file_path));
    const auto l_info = readNativeInfo(*l_loader, f_current.file_path);
    if (!l_info) {
        f_error = QStringLiteral("%1 is missing or not a plugin. %2").arg(f_current.file_path, l_loader->errorString());
        return nullptr;
    }
    if (l_info->id != f_current.id) {
        f_error = QStringLiteral("its file now holds the plugin ") + l_info->id;
        return nullptr;
    }
    f_error = problemWithInterface(l_loader->metaData(), *l_info);
    if (f_error.isEmpty()) {
        f_error = problemWith(*l_info);
    }
    if (!f_error.isEmpty()) {
        return nullptr;
    }

    const QString l_need = unmetNeed(*l_info);
    if (!l_need.isEmpty()) {
        f_error = QStringLiteral("it needs %1, which is not running").arg(l_need);
        return nullptr;
    }
    // What needs this plugin stops and restarts around an update, so the
    // plugin cannot need that in turn.
    const QStringList l_dependents = runningDependentsOf(f_current.id) + QStringList{f_current.id};
    for (const QString &l_wanted : l_info->needs) {
        const QString l_provider = providerOf(l_wanted);
        if (l_dependents.contains(l_provider)) {
            f_error = QStringLiteral("it needs %1, which needs it in turn").arg(l_provider);
            return nullptr;
        }
    }

    // Loading the code finds missing libraries and symbols while the old
    // version still runs.
    if (!l_loader->load()) {
        f_error = l_loader->errorString();
        return nullptr;
    }
    f_out = *l_info;
    return l_loader.release();
}

// --- Files and code ---

// What still points into a stopped plugin's library, as far as that can be
// told from outside.
QStringList PluginManager::leftoversOf(const void *f_module, const QHash<QString, std::weak_ptr<Service>> &f_services) const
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

// Logs how long the started plugins took to boot, slowest first, so an
// operator can see at a glance which plugins weigh on startup.
void PluginManager::reportBootTimes()
{
    QList<std::pair<QString, qint64>> l_booted;
    qint64 l_total = 0;
    for (const auto &[l_id, l_entry] : m_plugins) {
        if (l_entry.isRunning()) {
            l_booted.append({l_id, l_entry.info.boot_ms});
            l_total += l_entry.info.boot_ms;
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

QList<PluginInfo> PluginManager::plugins() const
{
    QList<PluginInfo> l_result;
    for (const auto &[l_id, l_entry] : m_plugins) {
        l_result.append(l_entry.info);
    }
    return l_result;
}

std::optional<PluginInfo> PluginManager::pluginInfo(const QString &f_id) const
{
    const auto l_it = m_plugins.find(f_id);
    return l_it == m_plugins.end() ? std::nullopt : std::optional(l_it->second.info);
}

QMap<QString, QString> PluginManager::abouts() const
{
    QMap<QString, QString> l_abouts;
    for (const auto &[l_id, l_entry] : m_plugins) {
        if (l_entry.isRunning() && !l_entry.context->about().isEmpty()) {
            l_abouts.insert(l_id, l_entry.context->about());
        }
    }
    return l_abouts;
}

} // namespace akashi
