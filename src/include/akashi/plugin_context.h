#pragma once

#include "akashi/area_rule.h"
#include "akashi/command_context.h"
#include "akashi/command_shadow.h"
#include "akashi/command_spec.h"
#include "akashi/config_entry.h"
#include "akashi/discord_message.h"
#include "akashi/grants.h"
#include "akashi/log_event.h"
#include "akashi/moderation.h"
#include "akashi/permission_types.h"
#include "akashi/plugin_info.h"
#include "akashi/schedule.h"
#include "akashi/service.h"
#include "akashi/text_filter.h"
#include "akashi_core_export.h"

#include <QByteArray>
#include <QDateTime>
#include <QSet>
#include <QSqlDatabase>
#include <QString>
#include <QStringList>
#include <QVariant>

#include <functional>
#include <memory>
#include <optional>

class QNetworkAccessManager;

namespace akashi {

class ServiceRegistry;

// Looks at one packet on its way to one client and may rewrite it. False
// drops the packet for that client.
using PacketInterceptorFn = std::function<bool(QString &f_header, QStringList &f_fields, int f_client_id)>;

// Everything one plugin can do to the server. Whatever a plugin adds here
// belongs to it and is removed when it stops.
//
// Each group below belongs to a name in the "uses" list of plugin.json. A
// call from a group that is not listed does nothing, returns false or an
// empty value, and names the missing entry in the log. That keeps a plugin
// to what its author and the server owner agreed on. It is no protection
// against a hostile native plugin, which runs in the same process.
//
// Main thread only.
class AKASHI_CORE_EXPORT PluginContext
{
  public:
    PluginContext(ServiceRegistry *f_services, const PluginInfo &f_info);
    ~PluginContext();

    PluginContext(const PluginContext &) = delete;
    PluginContext &operator=(const PluginContext &) = delete;

    QString pluginId() const;
    ServiceVersion pluginVersion() const;

    // The names "uses" can hold.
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

    // The plugin's own folder, data/plugins/<id>/, created on first use.
    QString dataFolder();
    // Files in that folder. A path that leaves it is refused. Writing keeps
    // the old file until the new one is complete, and is refused when the
    // disk is nearly full.
    QByteArray readFile(const QString &f_path) const;
    bool writeFile(const QString &f_path, const QByteArray &f_data);
    bool fileExists(const QString &f_path) const;

    // The plugin's own database, data/plugins/<id>.db. The server includes
    // it in maintenance and backups. For use on the main thread; a thread of
    // the plugin opens its own connection to databaseName().
    QSqlDatabase database();
    // Runs f_migration in a transaction when the database is older than
    // f_to_version, and stamps the new version on success. False when it
    // could not be brought there.
    bool migrateDatabase(int f_to_version, const std::function<bool(QSqlDatabase &)> &f_migration);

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
    // Runs in front of an existing command; a higher priority runs earlier.
    bool addCommandShadow(const QString &f_command, int f_priority, CommandShadowFn f_shadow);

    // --- "text-filters" ---

    // A lower order runs earlier. A filter that is not always active runs
    // only for players who carry the sanction of the same name.
    bool addTextFilter(const QString &f_id, int f_order, TextFilterFn f_filter, bool f_always_active,
                       const QSet<TextChannel> &f_channels = {TextChannel::Ic});
    bool addTextFilter(const QString &f_id, int f_order, ContextTextFilterFn f_filter, bool f_always_active,
                       const QSet<TextChannel> &f_channels = {TextChannel::Ic});

    // --- "permissions" ---

    bool addPermission(const PermissionInfo &f_permission);
    // Grants permissions while a condition holds; f_because is what /why
    // shows for it. No f_permissions means it is asked about every one.
    bool addGrantSource(const QString &f_id, const QString &f_because, GrantSource f_source,
                        const QSet<QString> &f_permissions = {});
    // A standing grant for one person or one role, on the whole server. A
    // grant for everyone and the super permission are the server owner's to
    // give. False as well when the permission does not exist.
    bool addGrant(const QString &f_permission, const Audience &f_audience);
    bool removeGrant(const QString &f_permission, const Audience &f_audience);
    // Takes a permission away from everyone who carries the sanction.
    bool addSanctionMask(const QString &f_sanction_id, const QString &f_permission_id);

    // --- "rules": events and area rules ---

    bool addObserver(const QString &f_event, int f_order, ObserverFunction f_function);
    bool addBeforeAction(const QString &f_name, BeforeActionFactory f_factory);
    bool addAfterAction(const QString &f_name, AfterActionFactory f_factory);
    bool addTransformAction(const QString &f_name, TransformActionFactory f_factory);
    bool publishEvent(const QString &f_event, const QVariantMap &f_payload);

    // --- "scheduler" ---

    // Job ids only have to be unique within the plugin; a job with a known
    // id replaces the earlier one. The postpone check can delay a due run by
    // half an hour.
    bool addJob(const QString &f_id, const Schedule &f_schedule, std::function<void()> f_action,
                const std::function<bool()> &f_postpone = {});
    void removeJob(const QString &f_id);
    std::optional<QDateTime> nextRunAt(const QString &f_id) const;

    // --- "console" ---

    // Adds a task to the server's console menu.
    bool addConsoleAction(const QString &f_title, std::function<void()> f_action);
    // Prints to the operator who started the running console task, or to the
    // server log outside of one.
    void printToConsole(const QString &f_text);

    // --- "packets" ---

    // An empty header sees every packet. A lower order runs earlier.
    bool addPacketInterceptor(const QString &f_header, int f_order, PacketInterceptorFn f_interceptor);

    // --- "log" ---

    bool log(const LogEvent &f_event);
    // The line logs show for events of this type. The plugin's own types
    // only; the server's are the owner's to change.
    bool addLogTemplate(const QString &f_type, const QString &f_template);
    // The recent log lines of an area, oldest first. Zero means all.
    QStringList recentLog(const QString &f_area, int f_count = 0) const;

    // --- "players" ---

    QList<TargetPlayer> players() const;
    std::optional<TargetPlayer> player(int f_client_id) const;

    // --- "world": areas and floors ---

    int areaCount() const;
    int floorCount() const;
    // Any property of an area by its name, like "name", "status" or
    // "player_count". Invalid for an unknown area or name.
    QVariant areaProperty(int f_area_id, const QString &f_name) const;
    // Changes a property the area lets others change. Text is converted to
    // what the property holds.
    bool setAreaProperty(int f_area_id, const QString &f_name, const QVariant &f_value);
    QString floorName(int f_floor_id) const;

    // --- "moderation" ---

    // Null when not allowed.
    ModerationService *moderation() const;

    // --- "discord" ---

    bool postToDiscord(const DiscordMessage &f_message);
    bool postToDiscord(const DiscordMultipartMessage &f_message);

    // --- "network" ---

    // The server's shared manager: handle each reply's own signals, not the
    // manager's. Null when not allowed.
    QNetworkAccessManager *networkManager() const;

    // --- "all-databases" ---

    // A read-only connection to the server's database ("main") or to the one
    // of another plugin, by its id.
    QSqlDatabase readDatabase(const QString &f_source);

    // --- "internals" ---

    // The server's own parts, for what nothing above covers. Their headers
    // come with the akashi_internals CMake target and can change with any
    // server build, so the plugin has to be rebuilt with every server. Null
    // when not allowed.
    ServiceRegistry *internals() const;

    // True when the plugin lists the feature. Otherwise the log says that
    // f_action needed it.
    bool allows(const QString &f_feature, const QString &f_action) const;

  private:
    std::shared_ptr<Service> findService(const QString &f_service_id) const;
    // One of the server's own services, or null when this server has none.
    template <typename T>
    std::shared_ptr<T> server(const char *f_service_id) const;
    QString settingsFile() const;
    std::optional<Grant> makeGrant(const QString &f_permission, const Audience &f_audience) const;

    ServiceRegistry *m_services;
    PluginInfo m_info;
    QString m_about;
    QList<ConfigEntry> m_settings;
};

} // namespace akashi
