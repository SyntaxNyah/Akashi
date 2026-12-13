#pragma once

#include "akashi/library_export.h"
#include "akashi/plugin_context.h"
#include "akashi/plugin_info.h"
#include "akashi/service.h"
#include "plugins/script_host_registry.h"

#include <QHash>
#include <QList>
#include <QMap>
#include <QObject>
#include <QString>
#include <QStringList>

#include <functional>
#include <map>
#include <memory>
#include <optional>

class QJsonObject;
class QLockFile;
class QPluginLoader;

namespace akashi {

class PluginConsumer;
class ServiceRegistry;

// What a program tells the PluginManager about itself.
struct PluginSetup
{
    // The names a plugin's "uses" list can hold.
    QStringList features = PluginContext::features();

    // Ids no plugin may have, because the program marks its own things with them.
    QStringList reserved_ids = {};

    // Names the state of the headers behind the feature "internals".
    QString headers_hash = {};

    // Makes the context each plugin gets; a PluginContext when left out.
    std::function<std::unique_ptr<PluginContext>(ServiceRegistry *f_services, const PluginInfo &f_info)> make_context = {};
};

// Finds, starts, stops and updates plugins, native ones and scripts alike.
//
// A plugin starts once every plugin it needs runs. One that cannot start
// takes only those down with it that need it. A plugin of type Plugin is
// started by the manager itself; every other kind goes to the part of the
// server that takes it, see PluginConsumer.
class AKASHI_LIBRARY_EXPORT PluginManager : public QObject, public Service
{
    Q_OBJECT

  public:
    PluginManager(ServiceRegistry *f_services, const QString &f_plugin_dir, const PluginSetup &f_setup = {},
                  QObject *parent = nullptr);
    ~PluginManager() override;

    QString serviceId() const override;
    ServiceVersion serviceVersion() const override;

    // Finds the plugins and starts those on the list, or all without one.
    void startPlugins(const QStringList &f_allowlist = {});
    void shutdownAll();

    // Starts a stopped or failed plugin from the file as it is on disk now.
    bool loadPlugin(const QString &f_id);
    // Refuses while other plugins need this one, unless f_cascade stops
    // those first.
    bool unloadPlugin(const QString &f_id, bool f_cascade = false);

    // Swaps a plugin for the file as it is on disk now, and restarts the
    // plugins that need it. A native file that cannot replace the running
    // version is refused before anything stops; one that fails to start
    // gives way to the old version again. False means the new file is not
    // running - pluginInfo() tells whether the old version still is.
    bool reloadPlugin(const QString &f_id);

    // Why the last of the three calls above returned false.
    QString lastError() const;

    QList<PluginInfo> plugins() const;
    std::optional<PluginInfo> pluginInfo(const QString &f_id) const;

    // The credit lines /about shows, by plugin id: those of the running
    // plugins that have one.
    QMap<QString, QString> abouts() const;

    ScriptHostRegistry &scriptHosts();

  Q_SIGNALS:
    /**
     * @brief Fires before a stopping plugin's registrations are removed.
     * Anything holding functions built by the plugin (like applied rules)
     * must drop them now, while the registries still know what it owned.
     */
    void pluginAboutToUnload(const QString &f_plugin_id);

    /**
     * @brief Fires after a plugin loaded at runtime and is running.
     */
    void pluginLoaded(const QString &f_plugin_id);

  private:
    struct PluginEntry
    {
        PluginInfo info;
        std::unique_ptr<PluginContext> context;

        // Native plugins only.
        QPluginLoader *loader = nullptr;
        QObject *instance = nullptr;
        // Who holds what the plugin provides; null for type Plugin.
        PluginConsumer *consumer = nullptr;

        bool isRunning() const { return info.state == PluginInfo::State::Started; }
    };

    void findNativePlugins();
    void findScripts();
    void addFound(const PluginInfo &f_info);
    QStringList waitingPlugins() const;
    void startAllReady();
    void reportBootTimes();

    QString problemWith(const PluginInfo &f_info) const;
    QString problemWithInterface(const QJsonObject &f_meta_data, const PluginInfo &f_info) const;
    QString unmetNeed(const PluginInfo &f_info) const;
    QString providerOf(const QString &f_need) const;
    QString circleFrom(const QString &f_id) const;
    QStringList runningDependentsOf(const QString &f_id) const;
    PluginConsumer *consumerOf(const QString &f_interface) const;

    bool refreshScript(PluginEntry &f_entry);
    bool startScript(PluginEntry &f_entry);
    bool startNative(PluginEntry &f_entry, QPluginLoader *f_loader);
    void markStarted(PluginEntry &f_entry, qint64 f_boot_ms);
    bool markFailed(PluginEntry &f_entry, const QString &f_error);
    bool refuse(const QString &f_id, const QString &f_error);
    void stopPlugin(PluginEntry &f_entry);
    void stopNative(PluginEntry &f_entry, bool f_call_stop = true);
    void removeRegistrations(const QString &f_id);
    bool reloadNative(PluginEntry &f_entry);
    void restartPlugins(const QStringList &f_ids);

    void prepareRunDirectory();
    QPluginLoader *openCopy(const QString &f_source);
    QPluginLoader *openNative(const PluginInfo &f_current, PluginInfo &f_out, QString &f_error);
    QStringList leftoversOf(const void *f_module, const QHash<QString, std::weak_ptr<Service>> &f_services) const;
    void unloadStopped();

    std::unique_ptr<PluginContext> makeContext(const PluginInfo &f_info) const;

    ServiceRegistry *m_services;
    PluginSetup m_setup;
    ScriptHostRegistry m_script_hosts;
    QString m_plugin_dir;
    QStringList m_allowlist;
    // References into it stay valid while plugins come and go.
    std::map<QString, PluginEntry> m_plugins;
    // The running plugins, in the order they started.
    QStringList m_start_order;
    QString m_last_error;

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
