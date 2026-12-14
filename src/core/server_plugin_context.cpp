#include "akashi/server_plugin_context.h"

#include "akashi/logging_categories.h"
#include "akashi/permissions.h"
#include "core/actions.h"
#include "core/command_service.h"
#include "core/console_menu.h"
#include "core/database_service.h"
#include "core/discord_hook.h"
#include "core/log_service.h"
#include "core/network_service.h"
#include "core/permission_registry.h"
#include "core/player_directory.h"
#include "core/scheduler.h"
#include "core/text_filter_registry.h"
#include "packets/packet_service.h"
#include "plugins/service_registry.h"
#include "shared/convert.h"
#include "shared/files.h"
#include "world/area.h"
#include "world/rule_registry.h"
#include "world/world.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMetaProperty>

#include <utility>

namespace akashi {

ServerPluginContext::ServerPluginContext(ServiceRegistry *f_services, const PluginInfo &f_info) :
    PluginContext(f_services, f_info)
{}

ServerPluginContext::~ServerPluginContext() = default;

bool ServerPluginContext::log(const LogEvent &f_event)
{
    return PluginContext::log(LogEntry(f_event));
}

QStringList ServerPluginContext::features()
{
    return {
        QStringLiteral("actions"),
        QStringLiteral("all-databases"),
        QStringLiteral("commands"),
        QStringLiteral("console"),
        QStringLiteral("discord"),
        QStringLiteral("internals"),
        QStringLiteral("log"),
        QStringLiteral("moderation"),
        QStringLiteral("network"),
        QStringLiteral("packets"),
        QStringLiteral("permissions"),
        QStringLiteral("players"),
        QStringLiteral("rules"),
        QStringLiteral("scheduler"),
        QStringLiteral("text-filters"),
        QStringLiteral("world"),
    };
}

template <typename T>
std::shared_ptr<T> ServerPluginContext::server(const char *f_service_id) const
{
    return serviceRegistry()->resolve<T>(QString::fromLatin1(f_service_id));
}

Database ServerPluginContext::database()
{
    const auto l_databases = server<DatabaseService>("akashi.database");
    if (!m_database.isOpen() && l_databases) {
        m_database = l_databases->openPluginDatabase(pluginId());
    }
    return m_database;
}

bool ServerPluginContext::migrateDatabase(int f_to_version, const std::function<bool(const Database &)> &f_migration)
{
    const auto l_databases = server<DatabaseService>("akashi.database");
    return l_databases && f_migration && database().update({{f_to_version, f_migration}}, l_databases->backupFolder());
}

bool ServerPluginContext::addCommandShadow(const QString &f_command, int f_priority, CommandShadowFn f_shadow)
{
    if (!allows(QStringLiteral("commands"), QStringLiteral("run in front of the command /") + f_command)) {
        return false;
    }
    const auto l_commands = server<CommandService>("akashi.commands");
    return l_commands && l_commands->shadowCommand(f_command, f_priority, std::move(f_shadow), pluginId());
}

bool ServerPluginContext::addTextFilter(const QString &f_id, int f_order, TextFilterFn f_filter, bool f_always_active,
                                        const QSet<TextChannel> &f_channels)
{
    if (!f_filter) {
        return false;
    }
    return addTextFilter(
        f_id, f_order,
        ContextTextFilterFn([l_filter = std::move(f_filter)](const QString &f_text, const TextFilterContext &) { return l_filter(f_text); }),
        f_always_active, f_channels);
}

bool ServerPluginContext::addTextFilter(const QString &f_id, int f_order, ContextTextFilterFn f_filter, bool f_always_active,
                                        const QSet<TextChannel> &f_channels)
{
    if (!allows(QStringLiteral("text-filters"), QStringLiteral("add the text filter ") + f_id)) {
        return false;
    }
    const auto l_filters = server<TextFilterRegistry>("akashi.textfilters");
    if (!l_filters || !f_filter || f_id.isEmpty() || l_filters->hasFilter(f_id)) {
        return false;
    }
    l_filters->registerFilter(f_id, f_order, std::move(f_filter), f_always_active, pluginId(), f_channels);
    return true;
}

bool ServerPluginContext::addPermission(const PermissionInfo &f_permission)
{
    if (!allows(QStringLiteral("permissions"), QStringLiteral("add the permission ") + f_permission.id) || f_permission.id.isEmpty()) {
        return false;
    }
    const auto l_permissions = server<PermissionRegistry>("akashi.permissions");
    return l_permissions && l_permissions->registerPermission(f_permission, pluginId());
}

bool ServerPluginContext::addGrantSource(const QString &f_id, const QString &f_because, GrantSource f_source,
                                         const QSet<QString> &f_permissions)
{
    if (!allows(QStringLiteral("permissions"), QStringLiteral("grant permissions through ") + f_id)) {
        return false;
    }
    const auto l_permissions = server<PermissionRegistry>("akashi.permissions");
    return l_permissions && l_permissions->registerGrantSource(f_id, f_because, std::move(f_source), pluginId(), f_permissions);
}

std::optional<Grant> ServerPluginContext::makeGrant(const QString &f_permission, const Audience &f_audience) const
{
    const QString l_permission = f_permission.toLower();
    const bool l_is_person = f_audience.kind == AudienceKind::Person && !f_audience.person_key.isEmpty();
    const bool l_is_role = f_audience.kind == AudienceKind::Role && !f_audience.role_id.isEmpty();
    if (l_permission.isEmpty() || l_permission == permission::super || (!l_is_person && !l_is_role)) {
        return std::nullopt;
    }
    Grant l_grant;
    l_grant.permission = l_permission;
    l_grant.audience = f_audience;
    l_grant.scope = GrantScope::Server;
    l_grant.owner = pluginId();
    return l_grant;
}

bool ServerPluginContext::addGrant(const QString &f_permission, const Audience &f_audience)
{
    if (!allows(QStringLiteral("permissions"), QStringLiteral("grant ") + f_permission)) {
        return false;
    }
    const auto l_permissions = server<PermissionRegistry>("akashi.permissions");
    const auto l_grant = makeGrant(f_permission, f_audience);
    return l_permissions && l_grant && l_permissions->addGrant(*l_grant);
}

bool ServerPluginContext::removeGrant(const QString &f_permission, const Audience &f_audience)
{
    if (!allows(QStringLiteral("permissions"), QStringLiteral("take back ") + f_permission)) {
        return false;
    }
    const auto l_permissions = server<PermissionRegistry>("akashi.permissions");
    const auto l_grant = makeGrant(f_permission, f_audience);
    return l_permissions && l_grant && l_permissions->removeGrant(*l_grant);
}

bool ServerPluginContext::addSanctionMask(const QString &f_sanction_id, const QString &f_permission_id)
{
    if (!allows(QStringLiteral("permissions"), QStringLiteral("tie a permission to the sanction ") + f_sanction_id)) {
        return false;
    }
    const auto l_permissions = server<PermissionRegistry>("akashi.permissions");
    return l_permissions && l_permissions->registerSanctionMask(f_sanction_id, f_permission_id, pluginId());
}

QStringList ServerPluginContext::actions() const
{
    const auto l_actions = server<Actions>("akashi.actions");
    return l_actions ? l_actions->names() : QStringList();
}

bool ServerPluginContext::addActionChange(const QString &f_action, int f_order, ActionChange f_function)
{
    if (!allows(QStringLiteral("actions"), QStringLiteral("change the action ") + f_action)) {
        return false;
    }
    const auto l_actions = server<Actions>("akashi.actions");
    return l_actions && l_actions->addChange(f_action, f_order, std::move(f_function), pluginId());
}

bool ServerPluginContext::addActionCheck(const QString &f_action, int f_order, ActionCheck f_function)
{
    if (!allows(QStringLiteral("actions"), QStringLiteral("check the action ") + f_action)) {
        return false;
    }
    const auto l_actions = server<Actions>("akashi.actions");
    return l_actions && l_actions->addCheck(f_action, f_order, std::move(f_function), pluginId());
}

bool ServerPluginContext::addActionView(const QString &f_action, int f_order, ActionView f_function)
{
    if (!allows(QStringLiteral("actions"), QStringLiteral("change the view of the action ") + f_action)) {
        return false;
    }
    const auto l_actions = server<Actions>("akashi.actions");
    return l_actions && l_actions->addView(f_action, f_order, std::move(f_function), pluginId());
}

bool ServerPluginContext::addActionDone(const QString &f_action, int f_order, ActionDone f_function)
{
    if (!allows(QStringLiteral("actions"), QStringLiteral("hear of the action ") + f_action)) {
        return false;
    }
    const auto l_actions = server<Actions>("akashi.actions");
    return l_actions && l_actions->addDone(f_action, f_order, std::move(f_function), pluginId());
}

Refusal ServerPluginContext::perform(const QString &f_action, int f_area_id, const QVariantMap &f_values, const QString &f_name)
{
    const auto l_actions = server<Actions>("akashi.actions");
    if (!l_actions || !allows(QStringLiteral("actions"), QStringLiteral("perform the action ") + f_action)) {
        return QStringLiteral("This plugin may not perform actions.");
    }
    const Outcome l_outcome = l_actions->perform(Actor::server(f_name.isEmpty() ? pluginId() : f_name), f_area_id, f_action, f_values);
    return l_outcome.is_done ? std::nullopt : Refusal(l_outcome.text);
}

Refusal ServerPluginContext::performFor(int f_identity_id, const QString &f_action, const QVariantMap &f_values)
{
    const auto l_actions = server<Actions>("akashi.actions");
    if (!l_actions || !allows(QStringLiteral("actions"), QStringLiteral("perform the action ") + f_action)) {
        return QStringLiteral("This plugin may not perform actions.");
    }
    const auto l_directory = server<PlayerDirectory>("akashi.players");
    const ClientIdentity *l_identity = l_directory ? l_directory->identityById(f_identity_id) : nullptr;
    if (!l_identity) {
        return QStringLiteral("The player is not there anymore.");
    }
    const Outcome l_outcome = l_actions->perform(l_identity->actor(), l_identity->areaId(), f_action, f_values);
    return l_outcome.is_done ? std::nullopt : Refusal(l_outcome.text);
}

bool ServerPluginContext::addObserver(const QString &f_event, int f_order, ObserverFunction f_function)
{
    if (!allows(QStringLiteral("rules"), QStringLiteral("listen to ") + f_event)) {
        return false;
    }
    const auto l_rules = server<RuleRegistry>("akashi.rules");
    if (!l_rules || !f_function) {
        return false;
    }
    l_rules->registerObserver(f_event, f_order, std::move(f_function), pluginId());
    return true;
}

bool ServerPluginContext::addBeforeAction(const QString &f_name, BeforeActionFactory f_factory)
{
    if (!allows(QStringLiteral("rules"), QStringLiteral("add the rule action ") + f_name)) {
        return false;
    }
    const auto l_rules = server<RuleRegistry>("akashi.rules");
    if (!l_rules || !f_factory || f_name.isEmpty() || l_rules->hasAction(f_name)) {
        return false;
    }
    l_rules->registerBeforeAction(f_name, std::move(f_factory), pluginId());
    return true;
}

bool ServerPluginContext::addAfterAction(const QString &f_name, AfterActionFactory f_factory)
{
    if (!allows(QStringLiteral("rules"), QStringLiteral("add the rule action ") + f_name)) {
        return false;
    }
    const auto l_rules = server<RuleRegistry>("akashi.rules");
    if (!l_rules || !f_factory || f_name.isEmpty() || l_rules->hasAction(f_name)) {
        return false;
    }
    l_rules->registerAfterAction(f_name, std::move(f_factory), pluginId());
    return true;
}

bool ServerPluginContext::addTransformAction(const QString &f_name, TransformActionFactory f_factory)
{
    if (!allows(QStringLiteral("rules"), QStringLiteral("add the rule action ") + f_name)) {
        return false;
    }
    const auto l_rules = server<RuleRegistry>("akashi.rules");
    if (!l_rules || !f_factory || f_name.isEmpty() || l_rules->hasAction(f_name)) {
        return false;
    }
    l_rules->registerTransformAction(f_name, std::move(f_factory), pluginId());
    return true;
}

bool ServerPluginContext::publishEvent(const QString &f_event, const QVariantMap &f_payload)
{
    if (!allows(QStringLiteral("rules"), QStringLiteral("publish ") + f_event)) {
        return false;
    }
    const auto l_rules = server<RuleRegistry>("akashi.rules");
    if (!l_rules) {
        return false;
    }
    RuleContext l_context;
    l_context.payload = f_payload;
    l_rules->notifyObservers(f_event, l_context);
    return true;
}

// Jobs carry the plugin id, so two plugins may pick the same name.
static QString jobId(const QString &f_plugin_id, const QString &f_id)
{
    return f_plugin_id + QLatin1Char(':') + f_id;
}

bool ServerPluginContext::addJob(const QString &f_id, const Schedule &f_schedule, std::function<void()> f_action,
                                 const std::function<bool()> &f_postpone)
{
    if (!allows(QStringLiteral("scheduler"), QStringLiteral("schedule ") + f_id)) {
        return false;
    }
    const auto l_scheduler = server<Scheduler>("akashi.scheduler");
    return l_scheduler && !f_id.isEmpty() && l_scheduler->schedule(jobId(pluginId(), f_id), f_schedule, std::move(f_action), pluginId(), f_postpone);
}

void ServerPluginContext::removeJob(const QString &f_id)
{
    if (!allows(QStringLiteral("scheduler"), QStringLiteral("cancel ") + f_id)) {
        return;
    }
    if (const auto l_scheduler = server<Scheduler>("akashi.scheduler")) {
        l_scheduler->cancel(jobId(pluginId(), f_id));
    }
}

std::optional<QDateTime> ServerPluginContext::nextRunAt(const QString &f_id) const
{
    if (!allows(QStringLiteral("scheduler"), QStringLiteral("look up ") + f_id)) {
        return std::nullopt;
    }
    const auto l_scheduler = server<Scheduler>("akashi.scheduler");
    return l_scheduler ? l_scheduler->nextRunAt(jobId(pluginId(), f_id)) : std::nullopt;
}

bool ServerPluginContext::addConsoleAction(const QString &f_title, std::function<void()> f_action)
{
    if (!allows(QStringLiteral("console"), QStringLiteral("add the console task ") + f_title)) {
        return false;
    }
    const auto l_console = server<ConsoleMenu>("akashi.console");
    return l_console && l_console->registerAction(f_title, std::move(f_action), pluginId());
}

void ServerPluginContext::printToConsole(const QString &f_text)
{
    if (!allows(QStringLiteral("console"), QStringLiteral("print to the console"))) {
        return;
    }
    if (ConsoleMenu *l_session = ConsoleMenu::activeSession()) {
        l_session->printOut(f_text);
        return;
    }
    qCInfo(akashiConsole).noquote() << f_text;
}

bool ServerPluginContext::addPacketInterceptor(const QString &f_header, int f_order, PacketInterceptorFn f_interceptor)
{
    if (!allows(QStringLiteral("packets"), QStringLiteral("change outgoing packets"))) {
        return false;
    }
    const auto l_packets = server<PacketService>("akashi.packets");
    if (!l_packets || !f_interceptor) {
        return false;
    }
    return l_packets->outboundInterceptors().registerInterceptor(
        f_header, f_order,
        [l_interceptor = std::move(f_interceptor)](Packet &f_packet, int f_session_id) {
            QString l_header = f_packet.header();
            QStringList l_fields = f_packet.fields();
            if (!l_interceptor(l_header, l_fields, f_session_id)) {
                return PacketInterceptors::Verdict::Drop;
            }
            f_packet.setHeader(l_header);
            f_packet.setFields(l_fields);
            return PacketInterceptors::Verdict::Pass;
        },
        pluginId());
}

QList<TargetPlayer> ServerPluginContext::players() const
{
    QList<TargetPlayer> l_players;
    if (!allows(QStringLiteral("players"), QStringLiteral("look at the players"))) {
        return l_players;
    }
    const auto l_actions = server<Actions>("akashi.actions");
    if (const auto l_directory = server<PlayerDirectory>("akashi.players")) {
        const QList<ClientIdentity *> l_identities = l_directory->identities();
        for (ClientIdentity *l_identity : l_identities) {
            l_players.append(TargetPlayer(l_identity, l_actions.get()));
        }
    }
    return l_players;
}

std::optional<TargetPlayer> ServerPluginContext::player(int f_identity_id) const
{
    if (!allows(QStringLiteral("players"), QStringLiteral("look at the players"))) {
        return std::nullopt;
    }
    const auto l_directory = server<PlayerDirectory>("akashi.players");
    ClientIdentity *l_identity = l_directory ? l_directory->identityById(f_identity_id) : nullptr;
    return l_identity ? std::optional<TargetPlayer>(TargetPlayer(l_identity, server<Actions>("akashi.actions").get())) : std::nullopt;
}

int ServerPluginContext::areaCount() const
{
    if (!allows(QStringLiteral("world"), QStringLiteral("count the areas"))) {
        return 0;
    }
    const auto l_world = server<World>("akashi.world");
    return l_world ? l_world->areaCount() : 0;
}

int ServerPluginContext::floorCount() const
{
    if (!allows(QStringLiteral("world"), QStringLiteral("count the floors"))) {
        return 0;
    }
    const auto l_world = server<World>("akashi.world");
    return l_world ? l_world->floorCount() : 0;
}

QVariant ServerPluginContext::areaProperty(int f_area_id, const QString &f_name) const
{
    if (!allows(QStringLiteral("world"), QStringLiteral("read an area's ") + f_name)) {
        return {};
    }
    const auto l_world = server<World>("akashi.world");
    const Area *l_area = l_world ? l_world->areaById(f_area_id) : nullptr;
    return l_area ? l_area->property(f_name.toUtf8().constData()) : QVariant();
}

bool ServerPluginContext::setAreaProperty(int f_area_id, const QString &f_name, const QVariant &f_value)
{
    if (!allows(QStringLiteral("world"), QStringLiteral("change an area's ") + f_name)) {
        return false;
    }
    const auto l_world = server<World>("akashi.world");
    Area *l_area = l_world ? l_world->areaById(f_area_id) : nullptr;
    if (!l_area) {
        return false;
    }
    const int l_index = l_area->metaObject()->indexOfProperty(f_name.toUtf8().constData());
    if (l_index < 0) {
        return false;
    }
    const QMetaProperty l_property = l_area->metaObject()->property(l_index);
    if (!l_property.isWritable()) {
        return false;
    }

    // Text is what scripts have; the area stores real types.
    if (f_value.typeId() == QMetaType::QString) {
        const std::optional<QVariant> l_value = convertValue(f_value, l_property.typeId());
        return l_value && l_property.write(l_area, *l_value);
    }
    return l_property.write(l_area, f_value);
}

QString ServerPluginContext::floorName(int f_floor_id) const
{
    if (!allows(QStringLiteral("world"), QStringLiteral("read a floor's name"))) {
        return {};
    }
    const auto l_world = server<World>("akashi.world");
    const Floor *l_floor = l_world ? l_world->floorById(f_floor_id) : nullptr;
    return l_floor ? l_floor->name : QString();
}

ModerationService *ServerPluginContext::moderation() const
{
    if (!allows(QStringLiteral("moderation"), QStringLiteral("moderate"))) {
        return nullptr;
    }
    return server<ModerationService>("akashi.moderation").get();
}

bool ServerPluginContext::postToDiscord(const DiscordMessage &f_message)
{
    if (!allows(QStringLiteral("discord"), QStringLiteral("post to Discord"))) {
        return false;
    }
    const auto l_hook = server<DiscordHook>("akashi.discordhook");
    if (!l_hook) {
        return false;
    }
    l_hook->post(f_message);
    return true;
}

bool ServerPluginContext::postToDiscord(const DiscordMultipartMessage &f_message)
{
    if (!allows(QStringLiteral("discord"), QStringLiteral("post to Discord"))) {
        return false;
    }
    const auto l_hook = server<DiscordHook>("akashi.discordhook");
    if (!l_hook) {
        return false;
    }
    l_hook->post(f_message);
    return true;
}

QNetworkAccessManager *ServerPluginContext::networkManager() const
{
    if (!allows(QStringLiteral("network"), QStringLiteral("use the network"))) {
        return nullptr;
    }
    const auto l_network = server<NetworkService>("akashi.network");
    return l_network ? l_network->networkManager() : nullptr;
}

Database ServerPluginContext::readDatabase(const QString &f_source)
{
    if (!allows(QStringLiteral("all-databases"), QStringLiteral("read the database ") + f_source)) {
        return {};
    }
    const auto l_databases = server<DatabaseService>("akashi.database");
    if (!l_databases) {
        return {};
    }
    Database &l_database = m_read_databases[f_source];
    if (!l_database.isOpen()) {
        l_database = l_databases->openReader(f_source);
    }
    return l_database;
}

ServiceRegistry *ServerPluginContext::internals() const
{
    return allows(QStringLiteral("internals"), QStringLiteral("use the server's internals")) ? serviceRegistry() : nullptr;
}

} // namespace akashi
