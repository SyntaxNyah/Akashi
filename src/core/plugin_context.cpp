#include "akashi/plugin_context.h"

#include "akashi/logging_categories.h"
#include "akashi/permissions.h"
#include "core/command_registry.h"
#include "core/config_store.h"
#include "core/console_menu.h"
#include "core/database_service.h"
#include "core/discord_hook.h"
#include "core/log_service.h"
#include "core/network_service.h"
#include "core/permission_registry.h"
#include "core/player_directory.h"
#include "core/scheduler.h"
#include "core/service_registry.h"
#include "core/text_filter_registry.h"
#include "proto/packet_service.h"
#include "shared/filesystem_service.h"
#include "world/area.h"
#include "world/rule_registry.h"
#include "world/world.h"

#include <QFile>
#include <QFileInfo>
#include <QMetaProperty>

#include <utility>

namespace akashi {

PluginContext::PluginContext(ServiceRegistry *f_services, const PluginInfo &f_info) :
    m_services(f_services),
    m_info(f_info),
    m_about(f_info.about)
{}

PluginContext::~PluginContext() = default;

QString PluginContext::pluginId() const { return m_info.id; }
ServiceVersion PluginContext::pluginVersion() const { return m_info.version; }

QStringList PluginContext::features()
{
    return {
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

bool PluginContext::uses(const QString &f_feature) const
{
    return m_info.uses.contains(f_feature);
}

bool PluginContext::allows(const QString &f_feature, const QString &f_action) const
{
    if (uses(f_feature)) {
        return true;
    }
    qCWarning(akashiPlugins).noquote() << QStringLiteral("Refused plugin %1 to %2: add \"%3\" to its \"uses\" list if that is intended").arg(m_info.id, f_action, f_feature);
    return false;
}

template <typename T>
std::shared_ptr<T> PluginContext::server(const char *f_service_id) const
{
    return m_services->resolve<T>(QString::fromLatin1(f_service_id));
}

void PluginContext::setAbout(const QString &f_text) { m_about = f_text; }
QString PluginContext::about() const { return m_about; }

QString PluginContext::settingsFile() const
{
    return QStringLiteral("plugins/") + m_info.id;
}

bool PluginContext::declareSettings(const QList<ConfigEntry> &f_entries, const QString &f_format)
{
    const auto l_config = server<ConfigStore>("akashi.config");
    if (!l_config) {
        return false;
    }
    for (const ConfigEntry &l_entry : f_entries) {
        m_settings.removeIf([&l_entry](const ConfigEntry &f_known) { return f_known.key() == l_entry.key(); });
        m_settings.append(l_entry);
    }
    return l_config->declarePlugin(m_info.id, m_settings, f_format);
}

QVariant PluginContext::setting(const QString &f_key) const
{
    const auto l_config = server<ConfigStore>("akashi.config");
    if (!l_config) {
        return {};
    }
    for (const ConfigEntry &l_entry : m_settings) {
        if (l_entry.key() == f_key) {
            return l_config->value(settingsFile(), f_key);
        }
    }
    return l_config->settings(settingsFile())->value(f_key);
}

bool PluginContext::setSetting(const QString &f_key, const QVariant &f_value)
{
    const auto l_config = server<ConfigStore>("akashi.config");
    if (!l_config) {
        return false;
    }
    QVariant l_value = f_value;
    for (const ConfigEntry &l_entry : std::as_const(m_settings)) {
        if (l_entry.key() == f_key && l_value.typeId() != l_entry.typeId()) {
            if (!l_value.convert(QMetaType(l_entry.typeId()))) {
                qCWarning(akashiPlugins) << "Plugin" << m_info.id << "wrote" << f_value << "to its setting" << f_key << "which holds another type; kept the old value";
                return false;
            }
        }
    }
    l_config->setValue(settingsFile(), f_key, l_value);
    l_config->settings(settingsFile())->sync();
    return true;
}

QString PluginContext::dataFolder()
{
    const auto l_files = server<FileSystemService>("akashi.filesystem");
    return l_files ? l_files->pluginDataDir(m_info.id) : QString();
}

QByteArray PluginContext::readFile(const QString &f_path) const
{
    const auto l_files = server<FileSystemService>("akashi.filesystem");
    const auto l_path = l_files ? l_files->pluginResolve(m_info.id, f_path) : std::nullopt;
    if (!l_path) {
        return {};
    }
    QFile l_file(*l_path);
    return l_file.open(QIODevice::ReadOnly) ? l_file.readAll() : QByteArray();
}

bool PluginContext::writeFile(const QString &f_path, const QByteArray &f_data)
{
    const auto l_files = server<FileSystemService>("akashi.filesystem");
    if (!l_files) {
        return false;
    }
    l_files->pluginDataDir(m_info.id);
    const auto l_path = l_files->pluginResolve(m_info.id, f_path);
    return l_path && !l_files->writeFile(*l_path, f_data);
}

bool PluginContext::fileExists(const QString &f_path) const
{
    const auto l_files = server<FileSystemService>("akashi.filesystem");
    const auto l_path = l_files ? l_files->pluginResolve(m_info.id, f_path) : std::nullopt;
    return l_path && QFileInfo::exists(*l_path);
}

QSqlDatabase PluginContext::database()
{
    const auto l_databases = server<DatabaseService>("akashi.database");
    return l_databases ? l_databases->pluginDatabase(m_info.id) : QSqlDatabase();
}

bool PluginContext::migrateDatabase(int f_to_version, const std::function<bool(QSqlDatabase &)> &f_migration)
{
    const QSqlDatabase l_database = database();
    if (!l_database.isOpen() || !f_migration) {
        return false;
    }
    return DatabaseService::schemaVersion(l_database) >= f_to_version ||
           DatabaseService::applyMigration(l_database, f_to_version, f_migration);
}

bool PluginContext::offerService(std::shared_ptr<Service> f_service)
{
    if (!f_service) {
        return false;
    }
    if (!m_info.offers.contains(f_service->serviceId())) {
        qCWarning(akashiPlugins) << "Refused plugin" << m_info.id << "to share the service" << f_service->serviceId() << "- add it to its \"offers\" list";
        return false;
    }
    return m_services->registerService(std::move(f_service), m_info.id);
}

std::shared_ptr<Service> PluginContext::findService(const QString &f_service_id) const
{
    if (!m_info.needs.contains(f_service_id)) {
        qCWarning(akashiPlugins) << "Refused plugin" << m_info.id << "the service" << f_service_id << "- add it to its \"needs\" list";
        return nullptr;
    }
    return m_services->resolve<Service>(f_service_id);
}

bool PluginContext::addCommand(const CommandSpec &f_spec, CommandHandler f_handler)
{
    if (!allows(QStringLiteral("commands"), QStringLiteral("add the command /") + f_spec.name)) {
        return false;
    }
    const auto l_commands = server<CommandRegistry>("akashi.commands");
    return l_commands && l_commands->registerCommand(f_spec, std::move(f_handler), m_info.id);
}

bool PluginContext::addCommand(const CommandSpec &f_spec)
{
    if (!allows(QStringLiteral("commands"), QStringLiteral("add the command /") + f_spec.name)) {
        return false;
    }
    const auto l_commands = server<CommandRegistry>("akashi.commands");
    return l_commands && l_commands->registerCommand(f_spec, m_info.id);
}

bool PluginContext::addCommandVariant(const QString &f_command, const CommandVariant &f_variant)
{
    if (!allows(QStringLiteral("commands"), QStringLiteral("extend the command /") + f_command)) {
        return false;
    }
    const auto l_commands = server<CommandRegistry>("akashi.commands");
    return l_commands && l_commands->registerVariant(f_command, f_variant, m_info.id);
}

bool PluginContext::addCommandShadow(const QString &f_command, int f_priority, CommandShadowFn f_shadow)
{
    if (!allows(QStringLiteral("commands"), QStringLiteral("run in front of the command /") + f_command)) {
        return false;
    }
    const auto l_commands = server<CommandRegistry>("akashi.commands");
    return l_commands && l_commands->shadowCommand(f_command, f_priority, std::move(f_shadow), m_info.id);
}

bool PluginContext::addTextFilter(const QString &f_id, int f_order, TextFilterFn f_filter, bool f_always_active,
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

bool PluginContext::addTextFilter(const QString &f_id, int f_order, ContextTextFilterFn f_filter, bool f_always_active,
                                  const QSet<TextChannel> &f_channels)
{
    if (!allows(QStringLiteral("text-filters"), QStringLiteral("add the text filter ") + f_id)) {
        return false;
    }
    const auto l_filters = server<TextFilterRegistry>("akashi.textfilters");
    if (!l_filters || !f_filter || f_id.isEmpty() || l_filters->hasFilter(f_id)) {
        return false;
    }
    l_filters->registerFilter(f_id, f_order, std::move(f_filter), f_always_active, m_info.id, f_channels);
    return true;
}

bool PluginContext::addPermission(const PermissionInfo &f_permission)
{
    if (!allows(QStringLiteral("permissions"), QStringLiteral("add the permission ") + f_permission.id) || f_permission.id.isEmpty()) {
        return false;
    }
    const auto l_permissions = server<PermissionRegistry>("akashi.permissions");
    return l_permissions && l_permissions->registerPermission(f_permission, m_info.id);
}

bool PluginContext::addGrantSource(const QString &f_id, const QString &f_because, GrantSource f_source,
                                   const QSet<QString> &f_permissions)
{
    if (!allows(QStringLiteral("permissions"), QStringLiteral("grant permissions through ") + f_id)) {
        return false;
    }
    const auto l_permissions = server<PermissionRegistry>("akashi.permissions");
    return l_permissions && l_permissions->registerGrantSource(f_id, f_because, std::move(f_source), m_info.id, f_permissions);
}

std::optional<Grant> PluginContext::makeGrant(const QString &f_permission, const Audience &f_audience) const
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
    l_grant.owner = m_info.id;
    return l_grant;
}

bool PluginContext::addGrant(const QString &f_permission, const Audience &f_audience)
{
    if (!allows(QStringLiteral("permissions"), QStringLiteral("grant ") + f_permission)) {
        return false;
    }
    const auto l_permissions = server<PermissionRegistry>("akashi.permissions");
    const auto l_grant = makeGrant(f_permission, f_audience);
    return l_permissions && l_grant && l_permissions->addGrant(*l_grant);
}

bool PluginContext::removeGrant(const QString &f_permission, const Audience &f_audience)
{
    if (!allows(QStringLiteral("permissions"), QStringLiteral("take back ") + f_permission)) {
        return false;
    }
    const auto l_permissions = server<PermissionRegistry>("akashi.permissions");
    const auto l_grant = makeGrant(f_permission, f_audience);
    return l_permissions && l_grant && l_permissions->removeGrant(*l_grant);
}

bool PluginContext::addSanctionMask(const QString &f_sanction_id, const QString &f_permission_id)
{
    if (!allows(QStringLiteral("permissions"), QStringLiteral("tie a permission to the sanction ") + f_sanction_id)) {
        return false;
    }
    const auto l_permissions = server<PermissionRegistry>("akashi.permissions");
    return l_permissions && l_permissions->registerSanctionMask(f_sanction_id, f_permission_id, m_info.id);
}

bool PluginContext::addObserver(const QString &f_event, int f_order, ObserverFunction f_function)
{
    if (!allows(QStringLiteral("rules"), QStringLiteral("listen to ") + f_event)) {
        return false;
    }
    const auto l_rules = server<RuleRegistry>("akashi.rules");
    if (!l_rules || !f_function) {
        return false;
    }
    l_rules->registerObserver(f_event, f_order, std::move(f_function), m_info.id);
    return true;
}

bool PluginContext::addBeforeAction(const QString &f_name, BeforeActionFactory f_factory)
{
    if (!allows(QStringLiteral("rules"), QStringLiteral("add the rule action ") + f_name)) {
        return false;
    }
    const auto l_rules = server<RuleRegistry>("akashi.rules");
    if (!l_rules || !f_factory || f_name.isEmpty() || l_rules->hasAction(f_name)) {
        return false;
    }
    l_rules->registerBeforeAction(f_name, std::move(f_factory), m_info.id);
    return true;
}

bool PluginContext::addAfterAction(const QString &f_name, AfterActionFactory f_factory)
{
    if (!allows(QStringLiteral("rules"), QStringLiteral("add the rule action ") + f_name)) {
        return false;
    }
    const auto l_rules = server<RuleRegistry>("akashi.rules");
    if (!l_rules || !f_factory || f_name.isEmpty() || l_rules->hasAction(f_name)) {
        return false;
    }
    l_rules->registerAfterAction(f_name, std::move(f_factory), m_info.id);
    return true;
}

bool PluginContext::addTransformAction(const QString &f_name, TransformActionFactory f_factory)
{
    if (!allows(QStringLiteral("rules"), QStringLiteral("add the rule action ") + f_name)) {
        return false;
    }
    const auto l_rules = server<RuleRegistry>("akashi.rules");
    if (!l_rules || !f_factory || f_name.isEmpty() || l_rules->hasAction(f_name)) {
        return false;
    }
    l_rules->registerTransformAction(f_name, std::move(f_factory), m_info.id);
    return true;
}

bool PluginContext::publishEvent(const QString &f_event, const QVariantMap &f_payload)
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
static QString jobId(const PluginInfo &f_info, const QString &f_id)
{
    return f_info.id + QLatin1Char(':') + f_id;
}

bool PluginContext::addJob(const QString &f_id, const Schedule &f_schedule, std::function<void()> f_action,
                           const std::function<bool()> &f_postpone)
{
    if (!allows(QStringLiteral("scheduler"), QStringLiteral("schedule ") + f_id)) {
        return false;
    }
    const auto l_scheduler = server<Scheduler>("akashi.scheduler");
    return l_scheduler && !f_id.isEmpty() && l_scheduler->schedule(jobId(m_info, f_id), f_schedule, std::move(f_action), m_info.id, f_postpone);
}

void PluginContext::removeJob(const QString &f_id)
{
    if (!allows(QStringLiteral("scheduler"), QStringLiteral("cancel ") + f_id)) {
        return;
    }
    if (const auto l_scheduler = server<Scheduler>("akashi.scheduler")) {
        l_scheduler->cancel(jobId(m_info, f_id));
    }
}

std::optional<QDateTime> PluginContext::nextRunAt(const QString &f_id) const
{
    if (!allows(QStringLiteral("scheduler"), QStringLiteral("look up ") + f_id)) {
        return std::nullopt;
    }
    const auto l_scheduler = server<Scheduler>("akashi.scheduler");
    return l_scheduler ? l_scheduler->nextRunAt(jobId(m_info, f_id)) : std::nullopt;
}

bool PluginContext::addConsoleAction(const QString &f_title, std::function<void()> f_action)
{
    if (!allows(QStringLiteral("console"), QStringLiteral("add the console task ") + f_title)) {
        return false;
    }
    const auto l_console = server<ConsoleMenu>("akashi.console");
    return l_console && l_console->registerAction(f_title, std::move(f_action), m_info.id);
}

void PluginContext::printToConsole(const QString &f_text)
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

bool PluginContext::addPacketInterceptor(const QString &f_header, int f_order, PacketInterceptorFn f_interceptor)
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
        [l_interceptor = std::move(f_interceptor)](Packet &f_packet, PacketContext &f_client) {
            QString l_header = f_packet.header();
            QStringList l_fields = f_packet.fields();
            if (!l_interceptor(l_header, l_fields, f_client.clientId())) {
                return PacketInterceptors::Verdict::Drop;
            }
            f_packet.setHeader(l_header);
            f_packet.setFields(l_fields);
            return PacketInterceptors::Verdict::Pass;
        },
        m_info.id);
}

bool PluginContext::log(const LogEvent &f_event)
{
    if (!allows(QStringLiteral("log"), QStringLiteral("write to the server log"))) {
        return false;
    }
    const auto l_log = server<LogService>("akashi.log");
    if (!l_log) {
        return false;
    }
    l_log->log(f_event);
    return true;
}

bool PluginContext::addLogTemplate(const QString &f_type, const QString &f_template)
{
    if (!allows(QStringLiteral("log"), QStringLiteral("add the log template ") + f_type)) {
        return false;
    }
    const auto l_log = server<LogService>("akashi.log");
    if (!l_log || l_log->hasTemplate(f_type)) {
        return false;
    }
    l_log->registerTemplate(f_type, f_template, m_info.id);
    return true;
}

QStringList PluginContext::recentLog(const QString &f_area, int f_count) const
{
    if (!allows(QStringLiteral("log"), QStringLiteral("read the server log"))) {
        return {};
    }
    QStringList l_lines;
    if (const auto l_log = server<LogService>("akashi.log")) {
        const QList<LogEvent> l_events = l_log->recentEvents(f_area, f_count);
        for (const LogEvent &l_event : l_events) {
            l_lines.append(l_log->formatEvent(l_event));
        }
    }
    return l_lines;
}

QList<TargetPlayer> PluginContext::players() const
{
    QList<TargetPlayer> l_players;
    if (!allows(QStringLiteral("players"), QStringLiteral("look at the players"))) {
        return l_players;
    }
    if (const auto l_directory = server<PlayerDirectory>("akashi.players")) {
        const QVector<ClientSession *> l_clients = l_directory->clients();
        for (ClientSession *l_client : l_clients) {
            l_players.append(TargetPlayer(l_client));
        }
    }
    return l_players;
}

std::optional<TargetPlayer> PluginContext::player(int f_client_id) const
{
    if (!allows(QStringLiteral("players"), QStringLiteral("look at the players"))) {
        return std::nullopt;
    }
    const auto l_directory = server<PlayerDirectory>("akashi.players");
    ClientSession *l_client = l_directory ? l_directory->clientById(f_client_id) : nullptr;
    return l_client ? std::optional<TargetPlayer>(TargetPlayer(l_client)) : std::nullopt;
}

int PluginContext::areaCount() const
{
    if (!allows(QStringLiteral("world"), QStringLiteral("count the areas"))) {
        return 0;
    }
    const auto l_world = server<World>("akashi.world");
    return l_world ? l_world->areaCount() : 0;
}

int PluginContext::floorCount() const
{
    if (!allows(QStringLiteral("world"), QStringLiteral("count the floors"))) {
        return 0;
    }
    const auto l_world = server<World>("akashi.world");
    return l_world ? l_world->floorCount() : 0;
}

QVariant PluginContext::areaProperty(int f_area_id, const QString &f_name) const
{
    if (!allows(QStringLiteral("world"), QStringLiteral("read an area's ") + f_name)) {
        return {};
    }
    const auto l_world = server<World>("akashi.world");
    const Area *l_area = l_world ? l_world->areaById(f_area_id) : nullptr;
    return l_area ? l_area->property(f_name.toUtf8().constData()) : QVariant();
}

bool PluginContext::setAreaProperty(int f_area_id, const QString &f_name, const QVariant &f_value)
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

    // Qt would turn any unknown text into true and any non-number into 0.
    QVariant l_value = f_value;
    if (f_value.typeId() == QMetaType::QString) {
        const QString l_text = f_value.toString();
        if (l_property.typeId() == QMetaType::Bool) {
            l_value = l_text == QStringLiteral("true") || l_text == QStringLiteral("1");
        }
        else if (l_property.typeId() == QMetaType::Int) {
            bool l_is_number = false;
            l_value = l_text.toInt(&l_is_number);
            if (!l_is_number) {
                return false;
            }
        }
    }
    return l_property.write(l_area, l_value);
}

QString PluginContext::floorName(int f_floor_id) const
{
    if (!allows(QStringLiteral("world"), QStringLiteral("read a floor's name"))) {
        return {};
    }
    const auto l_world = server<World>("akashi.world");
    const Floor *l_floor = l_world ? l_world->floorById(f_floor_id) : nullptr;
    return l_floor ? l_floor->name : QString();
}

ModerationService *PluginContext::moderation() const
{
    if (!allows(QStringLiteral("moderation"), QStringLiteral("moderate"))) {
        return nullptr;
    }
    return server<ModerationService>("akashi.moderation").get();
}

bool PluginContext::postToDiscord(const DiscordMessage &f_message)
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

bool PluginContext::postToDiscord(const DiscordMultipartMessage &f_message)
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

QNetworkAccessManager *PluginContext::networkManager() const
{
    if (!allows(QStringLiteral("network"), QStringLiteral("use the network"))) {
        return nullptr;
    }
    const auto l_network = server<NetworkService>("akashi.network");
    return l_network ? l_network->networkManager() : nullptr;
}

QSqlDatabase PluginContext::readDatabase(const QString &f_source)
{
    if (!allows(QStringLiteral("all-databases"), QStringLiteral("read the database ") + f_source)) {
        return {};
    }
    const auto l_databases = server<DatabaseService>("akashi.database");
    return l_databases ? l_databases->reader(f_source) : QSqlDatabase();
}

ServiceRegistry *PluginContext::internals() const
{
    return allows(QStringLiteral("internals"), QStringLiteral("use the server's internals")) ? m_services : nullptr;
}

} // namespace akashi
