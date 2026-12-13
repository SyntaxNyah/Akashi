#pragma once

#include "akashi/service.h"
#include "akashi_core_export.h"

#include <QHash>
#include <QList>
#include <QMap>
#include <QObject>
#include <QString>
#include <QStringList>

#include <memory>
#include <optional>

class QLockFile;
class QPluginLoader;

namespace akashi {

class IPlugin;
class ServiceRegistry;

struct PluginInfo
{
    QString id;
    ServiceVersion version;
    QStringList dependencies;
    QStringList services;
    QString file_path;

    // The credit line /about shows while the plugin runs, declared in the
    // manifest ("about" in plugin.json or the script header).
    QString about;

    // Set for script plugins: the language runtime ("lua", "python") and
    // the entry script the matching host runs. Empty for native plugins.
    QString runtime;
    QString entry_path;

    // Wall-clock time the plugin spent in its load, init and started
    // callbacks (plus mapping its binary) the last time it booted, so
    // operators can spot heavy plugins. 0 until it has started.
    qint64 boot_ms = 0;

    enum class State
    {
        Discovered,
        Loaded,
        Initialized,
        Started,
        Failed
    };
    State state = State::Discovered;
};

class AKASHI_CORE_EXPORT PluginManager : public QObject, public IService
{
    Q_OBJECT

  public:
    explicit PluginManager(ServiceRegistry *f_services, const QString &f_plugin_dir,
                           QObject *parent = nullptr);
    ~PluginManager() override;

    QString serviceId() const override;
    ServiceVersion serviceVersion() const override;

    bool startPlugins(const QStringList &f_allowlist = {});
    void shutdownAll();

    // Starts a stopped or failed plugin from the file as it is on disk now.
    bool loadPlugin(const QString &f_id);
    bool unloadPlugin(const QString &f_id, bool f_cascade = false);

    // Swaps a plugin for the file as it is on disk now, and restarts the
    // plugins that depend on it. A native file that cannot replace the
    // running version is refused before anything stops; one that fails to
    // start gives way to the old version again. False means the new file
    // is not running - pluginInfo() tells whether the old version still is.
    bool reloadPlugin(const QString &f_id);

    QList<PluginInfo> plugins() const;
    std::optional<PluginInfo> pluginInfo(const QString &f_id) const;

    // Overrides a running plugin's manifest-declared about line, for text
    // only known at runtime (a host's embedded interpreter version).
    // Unknown plugin ids are refused.
    void registerAbout(const QString &f_plugin_id, const QString &f_text);

    // The credit lines /about shows: every active plugin's about, keyed
    // by plugin id. Plugins without one simply do not appear.
    QMap<QString, QString> abouts() const;

    // Reads a script plugin's declaration header: the JSON object after the
    // "akashi-plugin" marker near the top of the file. Every field has a
    // default - the id falls back to the file name, the version to 1.0.0,
    // the runtime to the file extension - and the matching host plugin is
    // added to the dependencies. Returns nothing when the marker is absent
    // or the object does not parse.
    static std::optional<PluginInfo> parseScriptHeader(const QString &f_file_path);

  Q_SIGNALS:
    /**
     * @brief Fires while a plugin's registrations are being removed and
     * before the plugin object is deleted. Anything holding functions built by the
     * plugin (like applied rules) must drop them now.
     */
    void pluginAboutToUnload(const QString &f_plugin_id);

    /**
     * @brief Fires once a stopping plugin's registrations are gone, while
     * its code is still there. Anything picked out of a registry earlier
     * must be picked again now.
     */
    void pluginRegistrationsRemoved(const QString &f_plugin_id);

    /**
     * @brief Fires after a plugin loaded at runtime and is running.
     */
    void pluginLoaded(const QString &f_plugin_id);

  private:
    struct PluginEntry
    {
        PluginInfo info;
        QPluginLoader *loader = nullptr;
        IPlugin *instance = nullptr;

        bool isScript() const { return !info.runtime.isEmpty(); }
        bool isActive() const
        {
            return info.state == PluginInfo::State::Loaded ||
                   info.state == PluginInfo::State::Initialized ||
                   info.state == PluginInfo::State::Started;
        }
    };

    bool discover(const QStringList &f_allowlist);
    void prepareRunDirectory();
    QPluginLoader *openCopy(const QString &f_source);
    QPluginLoader *openUpdate(const PluginInfo &f_current, PluginInfo &f_out);
    bool startNative(PluginEntry &f_entry, QPluginLoader *f_loader);
    void stopNative(PluginEntry &f_entry, bool f_call_shutdown = true);
    QStringList leftoversOf(const void *f_module, const QHash<QString, std::weak_ptr<IService>> &f_services) const;
    void unloadStopped();
    bool reloadNative(const QString &f_id);
    QStringList runningDependentsOf(const QString &f_id) const;
    void restartPlugins(const QStringList &f_ids);
    void discoverFromScriptHosts();
    void loadDiscoveredScripts();
    void reportBootTimes();
    bool loadScriptEntry(PluginEntry &f_entry);
    void unloadScriptEntry(PluginEntry &f_entry);
    QStringList topologicalSort() const;
    bool validateServices(const PluginInfo &f_info) const;
    void cleanupPlugin(const QString &f_id);
    QStringList dependentsOf(const QString &f_id) const;

    ServiceRegistry *m_services;
    QString m_plugin_dir;
    QStringList m_allowlist;
    QHash<QString, PluginEntry> m_plugins;
    QStringList m_load_order;

    // Stopped plugins whose code leaves memory once the event loop is back
    // at rest, so nothing on the call stack or in the queue still needs it.
    QList<QPluginLoader *> m_stopped;

    // Native plugins run from copies in here, never from the installed
    // file: Windows locks the file of a loaded library, and an update that
    // fails needs the old version to go back to. The lock tells the next
    // server whether a left-behind directory is still in use.
    QString m_run_dir;
    std::unique_ptr<QLockFile> m_run_lock;
    int m_copy_count = 0;
};

} // namespace akashi
