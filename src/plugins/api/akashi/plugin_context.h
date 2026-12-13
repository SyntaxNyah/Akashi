#pragma once

#include "akashi/command_spec.h"
#include "akashi/config_entry.h"
#include "akashi/library_export.h"
#include "akashi/log_entry.h"
#include "akashi/plugin_info.h"
#include "akashi/service.h"

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVariant>

#include <memory>

namespace akashi {

class ServiceRegistry;

// What a plugin can do in every program that uses this library. A program
// with more to offer derives its own context from this one. Whatever a plugin
// adds here belongs to it and is removed when it stops.
//
// Each group below belongs to a name in the "uses" list of plugin.json. A
// call from a group that is not listed does nothing, returns false or an
// empty value, and names the missing entry in the log. That keeps a plugin
// to what its author and the program's owner agreed on. It is no protection
// against a hostile native plugin, which runs in the same process.
//
// Main thread only.
class AKASHI_LIBRARY_EXPORT PluginContext
{
  public:
    // f_data_dir gets a folder for each plugin.
    PluginContext(ServiceRegistry *f_services, const PluginInfo &f_info, const QString &f_data_dir = QStringLiteral("data/plugins"));
    virtual ~PluginContext();

    PluginContext(const PluginContext &) = delete;
    PluginContext &operator=(const PluginContext &) = delete;

    QString pluginId() const;
    ServiceVersion pluginVersion() const;

    // The names "uses" can hold everywhere.
    static QStringList features();
    bool uses(const QString &f_feature) const;

    // --- Always allowed: the plugin's own things ---

    // Replaces the credit line from plugin.json, for text only known while
    // running.
    void setAbout(const QString &f_text);
    QString about() const;

    // Declares settings in config/plugins/<id>.json; a later call adds to
    // them. Another format than JSON must have been registered by a plugin.
    // False when the file holds an unusable value.
    bool declareSettings(const QList<ConfigEntry> &f_entries, const QString &f_format = QStringLiteral("json"));
    // The checked value of a declared setting, or else what the file has.
    QVariant setting(const QString &f_key) const;
    // Saves right away. False when the value does not fit the setting's type.
    bool setSetting(const QString &f_key, const QVariant &f_value);

    template <typename T>
    T setting(const QString &f_key) const { return setting(f_key).value<T>(); }

    // The plugin's own folder, data/plugins/<id>/ unless the program
    // has another place for it, created on first use.
    QString dataFolder();
    // Files in that folder. A path that leaves it is refused. Writing keeps
    // the old file until the new one is complete, and is refused when the
    // disk is nearly full.
    QByteArray readFile(const QString &f_path) const;
    bool writeFile(const QString &f_path, const QByteArray &f_data);
    bool fileExists(const QString &f_path) const;

    // Shares a service with other plugins, for as long as this plugin runs.
    // Its id has to be in the "offers" list of plugin.json.
    bool offerService(std::shared_ptr<Service> f_service);

    // A service another plugin offers. Its id has to be in the "needs" list
    // of plugin.json. Null when it is missing or of another type.
    template <typename T>
    std::shared_ptr<T> service(const QString &f_service_id) const
    {
        return std::dynamic_pointer_cast<T>(findService(f_service_id));
    }

    // --- "commands" ---

    bool addCommand(const CommandSpec &f_spec, CommandHandler f_handler);
    // A command whose forms, each with its own handler, are in the spec.
    bool addCommand(const CommandSpec &f_spec);
    // Adds another form to a command of somebody else.
    bool addCommandVariant(const QString &f_command, const CommandVariant &f_variant);
    // --- "log" ---

    bool log(const LogEntry &f_entry);
    // The line logs show for events of this type. The plugin's own types
    // only; the program's are its owner's to change.
    bool addLogTemplate(const QString &f_type, const QString &f_template);
    // The recent log lines of a group, oldest first. Zero means all.
    QStringList recentLog(const QString &f_group, int f_count = 0) const;

    // True when the plugin lists the feature. Otherwise the log says that
    // f_action needed it.
    bool allows(const QString &f_feature, const QString &f_action) const;

  protected:
    ServiceRegistry *serviceRegistry() const;

  private:
    std::shared_ptr<Service> findService(const QString &f_service_id) const;
    QString settingsFile() const;
    QString pluginFolder() const;

    ServiceRegistry *m_services;
    PluginInfo m_info;
    QString m_data_dir;
    QString m_about;
    QList<ConfigEntry> m_settings;
};

} // namespace akashi
