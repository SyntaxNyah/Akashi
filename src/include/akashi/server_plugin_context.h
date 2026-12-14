#pragma once

#include "akashi/action.h"
#include "akashi/area_rule.h"
#include "akashi/command_context.h"
#include "akashi/command_shadow.h"
#include "akashi/database.h"
#include "akashi/discord_message.h"
#include "akashi/grants.h"
#include "akashi/log_event.h"
#include "akashi/moderation.h"
#include "akashi/permission_types.h"
#include "akashi/plugin_context.h"
#include "akashi/schedule.h"
#include "akashi/text_filter.h"
#include "akashi_core_export.h"

#include <QDateTime>
#include <QHash>
#include <QSet>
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
using PacketInterceptorFn = std::function<bool(QString &f_header, QStringList &f_fields, int f_client_session_id)>;

// Everything one plugin can do to the server, on top of what PluginContext
// offers in every program. The same rules apply to the groups here.
class AKASHI_CORE_EXPORT ServerPluginContext : public PluginContext
{
  public:
    ServerPluginContext(ServiceRegistry *f_services, const PluginInfo &f_info);
    ~ServerPluginContext() override;

    // The names "uses" can hold in a plugin for this server.
    static QStringList features();

    // --- Always allowed ---

    // The plugin's own database, data/plugins/<id>.db. The server includes
    // it in maintenance and backups. For use on the main thread; a thread of
    // the plugin gets its own connection from Database::opener().
    Database database();
    // Runs f_migration when the database is older than f_to_version, and
    // stamps the new version on success. A database with tables is copied to
    // data/backups first. False when it could not be brought there; nothing
    // has changed then.
    bool migrateDatabase(int f_to_version, const std::function<bool(const Database &)> &f_migration);

    // --- "commands" ---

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

    // --- "actions": what happens in an area ---
    //
    // Every action goes through the same steps, whoever starts it. The first
    // four functions join one of them; a lower order runs earlier. They
    // return false when the server has no action of that name.

    // The actions this server knows, like "play_music".
    QStringList actions() const;
    bool addActionChange(const QString &f_action, int f_order, ActionChange f_function);
    bool addActionCheck(const QString &f_action, int f_order, ActionCheck f_function);
    bool addActionView(const QString &f_action, int f_order, ActionView f_function);
    bool addActionDone(const QString &f_action, int f_order, ActionDone f_function);
    // Does something itself, under f_name or else the plugin's id. Values it
    // leaves out keep their defaults. Returns why it was refused.
    Refusal perform(const QString &f_action, int f_area_id, const QVariantMap &f_values, const QString &f_name = {});
    // Does it as a player, in the area where they are. They need the permission
    // and have to keep to the area rules, as if they did it themselves.
    Refusal performFor(int f_identity_id, const QString &f_action, const QVariantMap &f_values);

    // --- "events": what has happened and nobody could refuse ---

    // The events of the server are in event.h. Any other name works too, for
    // what another plugin publishes. A lower order runs earlier.
    bool addObserver(const QString &f_event, int f_order, ActionDone f_function);
    // Tells everybody who listens that something happened. With an area its
    // rules hear of it too.
    bool publishEvent(const QString &f_event, const QVariantMap &f_values, int f_area_id = -1);

    // --- "rules": what owners can attach to areas and floors ---
    //
    // A rule joins the same steps as the functions above, but only where
    // somebody attached it. The factory makes its function from the settings
    // that it was attached with. False when the name is taken.

    bool addChangeRule(const QString &f_name, RuleFactory<ActionChange> f_factory);
    bool addCheckRule(const QString &f_name, RuleFactory<ActionCheck> f_factory);
    // It can be attached to events as well.
    bool addDoneRule(const QString &f_name, RuleFactory<ActionDone> f_factory);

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

    // --- "players" ---

    QList<TargetPlayer> players() const;
    std::optional<TargetPlayer> player(int f_identity_id) const;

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
    // of another plugin, by its id. Not open when there is no such one.
    Database readDatabase(const QString &f_source);

    // --- "internals" ---

    // The server's own parts, for what nothing above covers. Their headers
    // come with the akashi_internals CMake target and can change with any
    // server build, so the plugin has to be rebuilt with every server. Null
    // when not allowed.
    ServiceRegistry *internals() const;

  private:
    // One of the server's own services, or null when this server has none.
    template <typename T>
    std::shared_ptr<T> server(const char *f_service_id) const;
    template <typename Function>
    bool addRule(const QString &f_name, RuleFactory<Function> f_factory);
    std::optional<Grant> makeGrant(const QString &f_permission, const Audience &f_audience) const;

    Database m_database;
    QHash<QString, Database> m_read_databases;
};

} // namespace akashi
