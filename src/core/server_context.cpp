//////////////////////////////////////////////////////////////////////////////////////
//    akashi - a server for Attorney Online 2                                       //
//    Copyright (C) 2020  scatterflower                                             //
//                                                                                  //
//    This program is free software: you can redistribute it and/or modify          //
//    it under the terms of the GNU Affero General Public License as                //
//    published by the Free Software Foundation, either version 3 of the            //
//    License, or (at your option) any later version.                               //
//                                                                                  //
//    This program is distributed in the hope that it will be useful,               //
//    but WITHOUT ANY WARRANTY; without even the implied warranty of                //
//    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the                 //
//    GNU Affero General Public License for more details.                           //
//                                                                                  //
//    You should have received a copy of the GNU Affero General Public License      //
//    along with this program.  If not, see <https://www.gnu.org/licenses/>.        //
//////////////////////////////////////////////////////////////////////////////////////
#include "core/server_context.h"

#include "akashi/event.h"
#include "akashi/log_event.h"
#include "akashi/logging_categories.h"
#include "akashi/sanctions.h"
#include "connection/listener.h"
#include "core/actions/area_actions.h"
#include "core/actions/background_actions.h"
#include "core/actions/character_actions.h"
#include "core/actions/evidence_actions.h"
#include "core/actions/ic_chat_actions.h"
#include "core/actions/judge_actions.h"
#include "core/actions/movement_actions.h"
#include "core/actions/music_actions.h"
#include "core/actions/ooc_chat_actions.h"
#include "core/arup_broadcaster.h"
#include "core/auth_throttle.h"
#include "core/authenticator_registry.h"
#include "core/broadcaster.h"
#include "core/client_session.h"
#include "core/command_service.h"
#include "core/config_service.h"
#include "core/console_menu.h"
#include "core/core_authenticators.h"
#include "core/database_service.h"
#include "core/db_manager.h"
#include "core/discord_hook.h"
#include "core/log_service.h"
#include "core/medieval_parser.h"
#include "core/moderation_service.h"
#include "core/network_service.h"
#include "core/permission_registry.h"
#include "core/rule_actions.h"
#include "core/scheduler.h"
#include "core/server_plugins.h"
#include "core/server_publisher.h"
#include "core/server_settings.h"
#include "core/text_filter_registry.h"
#include "log/text_log_writer.h"
#include "packets/area_music.h"
#include "packets/chat.h"
#include "packets/handshake.h"
#include "packets/ic.h"
#include "packets/moderation.h"
#include "packets/packet_service.h"
#include "plugins/plugin_manager.h"
#include "plugins/service_registry.h"
#include "protocol/ao2/chat.h"
#include "protocol/ao2/handshake.h"
#include "protocol/ao2/moderation.h"
#include "protocol/ao2/music.h"
#include "protocol/ao2/names.h"
#include "protocol/ao2/players.h"
#include "protocol/ao2_format.h"
#include "protocol/packet.h"
#include "server_commands/area_commands.h"
#include "server_commands/argument_types.h"
#include "server_commands/authentication_commands.h"
#include "server_commands/casing_commands.h"
#include "server_commands/messaging_commands.h"
#include "server_commands/moderation_commands.h"
#include "server_commands/music_commands.h"
#include "server_commands/plugin_commands.h"
#include "server_commands/roleplay_commands.h"
#include "server_commands/rule_commands.h"
#include "settings/setting_notifier.h"
#include "shared/crypto_helper.h"
#include "shared/files.h"
#include "shared/random.h"
#include "shared/thread_assert.h"
#include "world/area.h"
#include "world/config_loading.h"
#include "world/floor.h"
#include "world/jukebox.h"
#include "world/rule_registry.h"
#include "world/world.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSet>
#include <QTextStream>

#include <algorithm>
#include <utility>

// The most bytes one text from a client may have.
static const quint64 MAX_TEXT_BYTES = 30720;

// Long enough for somebody to finish typing a command with a player's ID.
static const int FREED_ID_REST_MS = 10000;

// What the text log writes in each logging mode. Anything else, like "modcall"
// or a plugin's mode, leaves it to write reports only.
static akashi::TextLogWriter::Mode textLogMode(const QString &f_logging_mode)
{
    if (f_logging_mode == QStringLiteral("full")) {
        return akashi::TextLogWriter::Mode::OneFile;
    }
    if (f_logging_mode == QStringLiteral("fullarea")) {
        return akashi::TextLogWriter::Mode::FilePerGroup;
    }
    return akashi::TextLogWriter::Mode::Off;
}

static bool fileExists(const QFileInfo &f) { return f.exists() && f.isFile(); }
static bool dirExists(const QFileInfo &f) { return f.exists() && f.isDir(); }

static bool verifyServerConfig(akashi::ConfigStore *f_store, ServerSettings *f_settings)
{
    auto path = [&](const QString &f) { return f_store->filePath(f); };

    QStringList l_dirs{path(""), path("text/")};
    for (const QString &d : l_dirs) {
        if (!dirExists(QFileInfo(d))) {
            qCCritical(akashiServer) << d + " does not exist!";
            return false;
        }
    }

    // Trigger ini-to-json migration before checking file existence.
    QSettings *l_areas = f_store->settings("areas");

    QStringList l_files{path("config.json"), path("areas.json"), path("backgrounds.txt"),
                        path("characters.txt"), path("music.json"),
                        path("text/8ball.txt"), path("text/gimp.txt"), path("text/praise.txt"),
                        path("text/reprimands.txt"), path("text/cdns.txt"), path("ipbans.json")};
    for (const QString &f : l_files) {
        if (!fileExists(QFileInfo(f))) {
            qCCritical(akashiServer) << f + " does not exist!";
            return false;
        }
    }

    if (l_areas->childGroups().size() < 1) {
        qCCritical(akashiServer) << "areas.json is invalid!";
        return false;
    }

    const int l_soft = f_settings->packet_rate_limit_soft();
    const int l_hard = f_settings->packet_rate_limit_hard();
    if (l_soft > 0 && l_hard <= l_soft) {
        qCritical("packet_rate_limit_hard must be greater than packet_rate_limit_soft!");
        return false;
    }
    if (l_soft <= 0)
        qWarning("packet_rate_limit_soft is 0 or less, warning threshold is disabled!");
    if (l_hard <= 0)
        qWarning("packet_rate_limit_hard is 0 or less, rate limiting is disabled!");

    return true;
}

static int resolveServerPort(akashi::ConfigStore *f_store, ServerSettings *f_settings)
{
    if (f_store->settings("config")->contains("Options/webao_port")) {
        qWarning("webao_port is deprecated, use port instead");
        return f_settings->webao_port();
    }
    return f_settings->port();
}

ExitCode ServerContext::start()
{
    AKASHI_ASSERT_THREAD_AFFINITY();
    setStage(Stage::Configuring);
    auto *l_config_service = new akashi::ConfigService(akashi::ConfigStore::resolveRootPath(), this);
    m_config_store = l_config_service;

    auto l_server_settings = new ServerSettings(m_config_store);
    const bool l_valid = l_server_settings->declare();

    // The roles file lives at permissions.json now; a leftover acl_roles
    // file (INI or JSON) migrates itself once and stays behind as a backup.
    m_config_store->migrateConfigFile(QStringLiteral("acl_roles"), QStringLiteral("json"), QStringLiteral("permissions"));

    if (!l_valid || !verifyServerConfig(m_config_store, l_server_settings)) {
        qCCritical(akashiServer) << "The server configuration is invalid!";
        delete l_server_settings;
        return ExitCode::InvalidConfig;
    }

    m_database_service = new akashi::DatabaseService(QStringLiteral("data"), this);
    if (!m_database_service->open(m_config_store->filePath("akashi.db"))) {
        delete l_server_settings;
        return ExitCode::DatabaseError;
    }

    m_services = new akashi::ServiceRegistry(this);
    m_services->registerService(std::make_shared<akashi::NetworkService>());
    m_services->registerService(std::shared_ptr<akashi::ConfigService>(l_config_service, [](auto *) {}));
    m_services->registerService(std::shared_ptr<akashi::DatabaseService>(m_database_service, [](auto *) {}));

    auto l_packets = std::make_shared<akashi::PacketService>();
    akashi::registerHandshakePackets(l_packets->handlers());
    akashi::registerChatPackets(l_packets->handlers());
    akashi::registerIcPackets(l_packets->handlers());
    akashi::registerAreaMusicPackets(l_packets->handlers());
    akashi::registerModerationPackets(l_packets->handlers());
    m_services->registerService(l_packets);

    m_port = resolveServerPort(m_config_store, l_server_settings);
    // buildCore constructs its own settings object.
    delete l_server_settings;

    buildCore();
    if (!db_manager->isReady()) {
        qCCritical(akashiServer) << "The database could not be updated for this version. Server not starting; the messages above say what failed.";
        return ExitCode::DatabaseError;
    }
    setStage(Stage::ServicesConstructed);

    ExitCode code = startListening();
    if (code != ExitCode::Ok) {
        return code;
    }

    std::function<bool()> l_busy_check;
    const int l_max_players = m_server_settings->maintenance_max_players();
    if (l_max_players >= 0) {
        l_busy_check = std::bind_front(&ServerContext::isMaintenanceBusy, this, l_max_players);
    }
    connect(m_database_service, &akashi::DatabaseService::maintenanceTriggered,
            logService(), &akashi::Log::runMaintenance);
    m_scheduler->schedule(
        QStringLiteral("database maintenance"),
        akashi::Schedule::fromDayWord(m_server_settings->maintenance_day(), m_server_settings->maintenance_time()),
        std::bind_front(&ServerContext::runDatabaseMaintenance, this),
        {}, l_busy_check);
    m_scheduler->schedule(
        QStringLiteral("database backups"),
        akashi::Schedule::fromDayWord(m_server_settings->backup_day(), m_server_settings->backup_time()),
        std::bind_front(&ServerContext::runDatabaseBackups, this));
    registerConsoleTasks();
    m_moderation->armStoredSanctions();
    setStage(Stage::ContentLoaded);

    const QString l_plugin_dir = QDir(m_config_store->rootPath()).absoluteFilePath(QStringLiteral("../plugins"));
    m_plugin_manager = new akashi::PluginManager(m_services, l_plugin_dir, akashi::serverPluginSetup(), this);
    m_services->registerService(std::make_shared<akashi::ServerPluginStarter>());
    m_services->registerService(std::shared_ptr<akashi::PluginManager>(m_plugin_manager, [](auto *) {}));
    // Applied rules hold functions built by plugin code; the server drops
    // them before the plugin object is deleted.
    connect(m_plugin_manager, &akashi::PluginManager::pluginAboutToUnload,
            this, &ServerContext::onPluginAboutToUnload);
    // A plugin loaded at runtime registers commands the owner's extensions
    // may address; re-applying is idempotent.
    connect(m_plugin_manager, &akashi::PluginManager::pluginLoaded, this, &ServerContext::onPluginLoaded);

    const QStringList l_plugin_allowlist = akashi::readEntries(configPath("plugins.ini"));
    m_plugin_manager->startPlugins(l_plugin_allowlist);
    m_command_registry->applyExtensions(configPath("command_extensions.json"),
                                        std::bind_front(&akashi::PermissionRegistry::isRegistered, m_permission_registry));
    // Config grants apply after the plugins start, like the extensions,
    // so grants of plugin-registered permissions land too - and the role
    // quarantine runs once every permission that will exist does.
    reconcilePermissions();
    setStage(Stage::PluginsLoaded);

    // The one active authentication system resolves after the plugins
    // started, so a plugin-provided system can be the configured one. The
    // socket already listens, but start() runs in a single event loop
    // turn: no connection is serviced before this resolves.
    if (!resolveActiveAuthenticator()) {
        return ExitCode::InvalidConfig;
    }
    // Looking at the configuration must not create an account or write into it.
    if (!QCoreApplication::arguments().contains(QStringLiteral("--check-config"))) {
        bootstrapRootAccount();
        bootstrapModpass();
    }

    setStage(Stage::Listening);
    setStage(Stage::Running);
    return ExitCode::Ok;
}

QString ServerContext::configuredAuthSystemId() const
{
    const QString l_configured = m_server_settings->auth().trimmed();
    if (l_configured.compare(QLatin1String("simple"), Qt::CaseInsensitive) == 0) {
        return QStringLiteral("password");
    }
    if (l_configured.compare(QLatin1String("advanced"), Qt::CaseInsensitive) == 0) {
        return QStringLiteral("username");
    }
    return l_configured;
}

bool ServerContext::resolveActiveAuthenticator()
{
    const QString l_system_id = configuredAuthSystemId();
    if (!m_authenticator_registry->setActive(l_system_id)) {
        // Never fall back to a weaker system: an unresolvable id stops the
        // server before anybody can log in.
        qCCritical(akashiServer).noquote() << QStringLiteral("No authentication system named \"%1\" is registered; the server cannot start. Check the auth setting, or load the plugin that provides it.").arg(l_system_id);
        return false;
    }
    return true;
}

QString ServerContext::generateBootstrapSecret() const
{
    // Hex-spelled random secret as long as the configured minimum password
    // length demands, floored at the setting's own default for the
    // degenerate zero case.
    const int l_length = std::max(m_server_settings->pass_min_length(), 8);
    return QString::fromLatin1(CryptoHelper::randbytes((l_length + 1) / 2).toHex()).left(l_length);
}

void ServerContext::bootstrapRootAccount()
{
    if (m_authenticator_registry->activeId() != QStringLiteral("username")) {
        return;
    }
    if (db_manager->fetchCredentials(QStringLiteral("root"))) {
        return;
    }

    const QString l_password = generateBootstrapSecret();
    if (!db_manager->createUser(QStringLiteral("root"), CryptoHelper::randbytes(16), l_password, akashi::AclRolesHandler::SUPER_ID)) {
        qCCritical(akashiServer) << "Unable to create the root account; see the database log.";
        return;
    }

    // Console only - this banner must never route through the LogService,
    // so the password cannot land in a log file.
    qCInfo(akashiServer).noquote() << QStringLiteral(
                                          "\n==================================================================\n"
                                          "  No root account existed, so one was created.\n"
                                          "  Username: root\n"
                                          "  Password: %1\n"
                                          "  Log in with /login root <password> and change the password in\n"
                                          "  the console's authentication menu or with /changepass.\n"
                                          "  This password is shown once and never logged.\n"
                                          "==================================================================")
                                          .arg(l_password);
}

void ServerContext::bootstrapModpass()
{
    if (m_authenticator_registry->activeId() != QStringLiteral("password")) {
        return;
    }
    if (!m_server_settings->modpass().isEmpty()) {
        return;
    }

    // The same ConfigStore write path as the console menu's modpass item:
    // live immediately, persisted to config.json.
    const QString l_modpass = generateBootstrapSecret();
    m_server_settings->modpass.set(l_modpass);
    m_config_store->settings(QStringLiteral("config"))->sync();

    // Console only - this banner must never route through the LogService,
    // so the modpass cannot land in a log file.
    qCInfo(akashiServer).noquote() << QStringLiteral(
                                          "\n==================================================================\n"
                                          "  No modpass was set, so one was generated.\n"
                                          "  Modpass: %1\n"
                                          "  Log in with /login and change it in the console's\n"
                                          "  authentication menu; it is stored in config.json.\n"
                                          "==================================================================")
                                          .arg(l_modpass);
}

QString ServerContext::activeAuthSystemId() const
{
    return m_authenticator_registry->activeId();
}

void ServerContext::buildCore()
{
    m_server_settings = new ServerSettings(m_config_store);
    m_areas_ini = m_config_store->settings("areas");

    m_text_data.magic_8ball = akashi::readLines(configPath("text/8ball.txt"));
    m_text_data.praises = akashi::readLines(configPath("text/praise.txt"));
    m_text_data.reprimands = akashi::readLines(configPath("text/reprimands.txt"));
    m_text_data.gimps = akashi::readLines(configPath("text/gimp.txt"));
    m_text_data.filters = akashi::readLines(configPath("text/filter.txt"));
    m_text_data.compiled_filters.clear();
    for (const QString &l_pattern : std::as_const(m_text_data.filters))
        m_text_data.compiled_filters.append(QRegularExpression(l_pattern, QRegularExpression::CaseInsensitiveOption));
    m_text_data.cdns = akashi::readLines(configPath("text/cdns.txt"));
    if (m_text_data.cdns.isEmpty())
        m_text_data.cdns = QStringList{"cdn.discord.com"};

    QSettings &l_dice_ini = *m_config_store->settings("dice");
    const QStringList l_dices = l_dice_ini.childGroups();
    for (const QString &dice : l_dices) {
        l_dice_ini.beginGroup(dice);
        int max = l_dice_ini.value("max").toInt();
        QStringList faces;
        for (int i = 1; i <= max; ++i) {
            QString key = QString::number(i);
            if (l_dice_ini.contains(key)) {
                faces.append(l_dice_ini.value(key).toString());
            }
            else {
                qCCritical(akashiServer) << "dice.ini max mismatch!";
                break;
            }
        }
        m_text_data.dice_faces[dice] = faces;
        l_dice_ini.endGroup();
    }

    timer = new QTimer(this);

    if (m_services) {
        m_packets = m_services->resolve<akashi::PacketService>("akashi.packets");
    }
    db_manager = new DbManager(m_database_service->database());
    acl_roles_handler = new akashi::AclRolesHandler(this);
    acl_roles_handler->loadFile(configPath("permissions.json"));
    refreshCmPowers();

    m_permission_registry = new akashi::PermissionRegistry;
    m_command_registry = new akashi::CommandService(this);
    // Before anything that uses them, plugins included.
    akashi::commands::registerArgumentTypes(*m_command_registry);
    m_rule_registry = new akashi::RuleRegistry;
    akashi::registerCoreRuleActions(this, m_rule_registry);

    m_console_menu = new akashi::ConsoleMenu(this, this);
    m_services->registerService(std::shared_ptr<akashi::ConsoleMenu>(m_console_menu, [](auto *) {}));

    m_scheduler = new akashi::Scheduler(this);
    m_services->registerService(std::shared_ptr<akashi::Scheduler>(m_scheduler, [](auto *) {}));

    auto l_network_service = m_services->resolve<akashi::NetworkService>(QStringLiteral("akashi.network"));
    m_discord_hook = new akashi::DiscordHook(l_network_service ? l_network_service->networkManager() : nullptr, this);
    m_services->registerService(std::shared_ptr<akashi::DiscordHook>(m_discord_hook, [](auto *) {}));

    m_world = new akashi::World(m_rule_registry, m_services, m_areas_ini, this);
    m_services->registerService(std::shared_ptr<akashi::World>(m_world, [](auto *) {}));
    m_services->registerService(std::shared_ptr<akashi::PlayerDirectory>(&m_player_directory, [](auto *) {}));
    connect(m_world, &akashi::World::areaBuilt, this, &ServerContext::onAreaBuilt);
    connect(m_world, &akashi::World::areaAboutToBeRemoved, this, &ServerContext::onAreaAboutToBeRemoved);

    m_text_filter_registry = new akashi::TextFilterRegistry;

    // The word filter guards both chat surfaces; the sanction filters
    // below stay IC-only, so /gimp and friends never touch OOC.
    m_text_filter_registry->registerFilter(
        QStringLiteral("word-filter"), 100, std::bind_front(&ServerContext::applyWordFilter, this), true, QStringLiteral("core"), {akashi::TextChannel::Ic, akashi::TextChannel::Ooc});

    m_text_filter_registry->registerFilter(
        QStringLiteral("gimped"), 200, std::bind_front(&ServerContext::applyGimpFilter, this), false, QStringLiteral("core"));

    m_medieval_parser = std::make_unique<MedievalParser>(configPath("text/autorp.json"));
    m_text_filter_registry->registerFilter(
        QStringLiteral("medieval"), 300, std::bind_front(&ServerContext::applyMedievalFilter, this), false, QStringLiteral("core"));

    m_text_filter_registry->registerFilter(
        QStringLiteral("shaken"), 400, &ServerContext::applyShakeFilter, false, QStringLiteral("core"));

    m_text_filter_registry->registerFilter(
        QStringLiteral("disemvoweled"), 500, &ServerContext::applyDisemvowelFilter, false, QStringLiteral("core"));

    m_auth_throttle = new akashi::AuthThrottle(m_server_settings->max_login_attempts(),
                                               m_server_settings->login_lockout_seconds());

    // Every authentication system the server could run; plugins add their
    // own before the launch-time resolution picks the one active system.
    m_authenticator_registry = new akashi::AuthenticatorRegistry;
    m_authenticator_registry->registerAuthenticator(
        std::make_shared<akashi::PasswordAuthenticator>(m_server_settings), QStringLiteral("core"));
    m_authenticator_registry->registerAuthenticator(
        std::make_shared<akashi::UsernameAuthenticator>(db_manager), QStringLiteral("core"));

    m_log_service = new akashi::LogService(m_config_store, m_server_settings->logbuffer(), this);

    m_text_writer = std::make_shared<akashi::TextLogWriter>(m_log_service, textLogMode(loggingMode()), QStringLiteral("logs"));
    m_log_service->addWriter(m_text_writer, QStringLiteral("core"));
    m_log_service->setLoggingMode(loggingMode());

    m_services->registerService(std::shared_ptr<akashi::CommandService>(m_command_registry, [](auto *) {}));
    m_services->registerService(std::shared_ptr<akashi::PermissionRegistry>(m_permission_registry, [](auto *) {}));
    m_services->registerService(std::shared_ptr<akashi::LogService>(m_log_service, [](auto *) {}));
    m_services->registerService(std::shared_ptr<akashi::TextFilterRegistry>(m_text_filter_registry, [](auto *) {}));
    m_services->registerService(std::shared_ptr<akashi::RuleRegistry>(m_rule_registry, [](auto *) {}));
    m_actions = new akashi::Actions(*m_world, m_player_directory, *m_rule_registry, *m_log_service, m_services);
    m_music_actions = std::make_unique<akashi::MusicActions>(*m_actions, *m_world);
    m_background_actions = std::make_unique<akashi::BackgroundActions>(*m_actions, *m_music_actions, *m_config_store, *m_server_settings);
    m_services->registerService(std::shared_ptr<akashi::Actions>(m_actions, [](auto *) {}));
    m_services->registerService(std::shared_ptr<akashi::AuthenticatorRegistry>(m_authenticator_registry, [](auto *) {}));
    m_ic_chat_actions = std::make_unique<akashi::IcChatActions>(*m_actions, m_player_directory, *m_server_settings, m_message_floodguard);
    m_ooc_chat_actions = std::make_unique<akashi::OocChatActions>(*m_actions, *m_world, m_player_directory, *m_server_settings);
    m_evidence_actions = std::make_unique<akashi::EvidenceActions>(*m_actions, m_player_directory);
    m_area_actions = std::make_unique<akashi::AreaActions>(*m_actions, m_player_directory, *m_server_settings);
    m_judge_actions = std::make_unique<akashi::JudgeActions>(*m_actions, m_player_directory);
    m_broadcaster = std::make_unique<akashi::Broadcaster>(*m_world, m_player_directory, m_characters);
    m_movement_actions = std::make_unique<akashi::MovementActions>(*m_actions, m_player_directory, *m_world, m_characters, *m_broadcaster, *m_server_settings);
    m_character_actions = std::make_unique<akashi::CharacterActions>(*m_actions, m_player_directory, m_characters, *m_broadcaster);
    m_moderation = std::make_shared<akashi::CoreModerationService>(*db_manager, m_player_directory, m_characters, *m_scheduler, *m_log_service, *m_rule_registry, m_services);
    m_services->registerService(m_moderation);
}

std::optional<QString> ServerContext::applyWordFilter(const QString &f_text) const
{
    QString l_result = f_text;
    for (const QRegularExpression &l_re : std::as_const(m_text_data.compiled_filters))
        l_result.replace(l_re, QStringLiteral("❌"));
    return l_result;
}

std::optional<QString> ServerContext::applyGimpFilter(const QString &f_text) const
{
    const QStringList l_list = gimpList();
    // A present-but-empty gimp.txt leaves nothing to swap in; pass the real
    // text through rather than index an empty list. Returning nullopt here
    // would drop the message and silently mute the gimped player instead.
    return l_list.isEmpty() ? f_text : akashi::randomEntry(l_list);
}

std::optional<QString> ServerContext::applyMedievalFilter(const QString &f_text) const
{
    return m_medieval_parser->degrootify(f_text);
}

std::optional<QString> ServerContext::applyShakeFilter(const QString &f_text)
{
    QStringList l_words = f_text.split(QStringLiteral(" "));
    std::shuffle(l_words.begin(), l_words.end(), *QRandomGenerator::global());
    return l_words.join(QStringLiteral(" "));
}

std::optional<QString> ServerContext::applyDisemvowelFilter(const QString &f_text)
{
    static const QRegularExpression l_vowels(QStringLiteral("[AEIOUaeiou]"));
    return QString(f_text).remove(l_vowels);
}

void ServerContext::onPluginLoaded()
{
    m_command_registry->applyExtensions(configPath("command_extensions.json"),
                                        std::bind_front(&akashi::PermissionRegistry::isRegistered, m_permission_registry));
    // A plugin that registered permissions changed what the catalog
    // knows, so the offers and the quarantine are recomputed against it.
    reconcilePermissions();
}

void ServerContext::registerConsoleTasks()
{
    m_console_menu->registerScheduledAction(
        QStringLiteral("database maintenance"),
        std::bind_front(&ServerContext::nextScheduledRun, this, QStringLiteral("database maintenance")),
        std::bind_front(&ServerContext::runMaintenanceAndReport, this));

    m_console_menu->registerScheduledAction(
        QStringLiteral("database backups"),
        std::bind_front(&ServerContext::nextScheduledRun, this, QStringLiteral("database backups")),
        std::bind_front(&ServerContext::runBackupsAndReport, this));

    m_console_menu->registerAction(QStringLiteral("show recent bans"), std::bind_front(&ServerContext::showRecentBans, this));

    m_console_menu->registerAction(QStringLiteral("show stored sanctions"), std::bind_front(&ServerContext::showStoredSanctions, this));

    m_console_menu->registerAction(QStringLiteral("show database overview"), std::bind_front(&ServerContext::showDatabaseOverview, this));
}

bool ServerContext::isMaintenanceBusy(int f_max_players)
{
    return playerCount() > f_max_players;
}

void ServerContext::runDatabaseMaintenance()
{
    m_database_service->runMaintenanceNow(m_server_settings->maintenance_vacuum());
}

void ServerContext::runDatabaseBackups()
{
    m_database_service->runBackups(m_server_settings->backup_keep());
}

std::optional<QDateTime> ServerContext::nextScheduledRun(const QString &f_job_id) const
{
    return m_scheduler->nextRunAt(f_job_id);
}

void ServerContext::runMaintenanceAndReport()
{
    m_database_service->runMaintenanceNow(m_server_settings->maintenance_vacuum());
    if (auto *l_session = akashi::ConsoleMenu::activeSession()) {
        l_session->printOut(QStringLiteral("Maintenance finished; timings are in the server log."));
    }
}

void ServerContext::runBackupsAndReport()
{
    const int l_written = m_database_service->runBackups(m_server_settings->backup_keep());
    if (auto *l_session = akashi::ConsoleMenu::activeSession()) {
        l_session->printOut(QStringLiteral("Backed up %1 database(s).").arg(l_written));
    }
}

void ServerContext::showRecentBans()
{
    auto *l_session = akashi::ConsoleMenu::activeSession();
    if (!l_session) {
        return;
    }
    const QList<DbManager::BanInfo> l_bans = db_manager->recentBans();
    if (l_bans.isEmpty()) {
        l_session->printOut(QStringLiteral("No bans on record."));
        return;
    }
    for (const DbManager::BanInfo &l_ban : l_bans) {
        const QString l_format = QStringLiteral("yyyy-MM-dd hh:mm");
        l_session->printOut(QStringLiteral("#%1 | %2 | banned %3 | until %4 | by %5 | %6")
                                .arg(l_ban.id)
                                .arg(l_ban.ipid,
                                     l_ban.issued().toString(l_format),
                                     l_ban.untilText(QStringLiteral("permanent"), l_format), l_ban.moderator, l_ban.reason));
    }
}

void ServerContext::showStoredSanctions()
{
    auto *l_session = akashi::ConsoleMenu::activeSession();
    if (!l_session) {
        return;
    }
    const QList<DbManager::SanctionInfo> l_rows = db_manager->allSanctions();
    if (l_rows.isEmpty()) {
        l_session->printOut(QStringLiteral("No stored sanctions."));
        return;
    }
    for (const DbManager::SanctionInfo &l_row : l_rows) {
        const QString l_until = l_row.expires < 0
                                    ? QStringLiteral("until lifted by hand")
                                    : QStringLiteral("until ") + QDateTime::fromSecsSinceEpoch(l_row.expires).toString(QStringLiteral("yyyy-MM-dd hh:mm"));
        QString l_line = QStringLiteral("%1 | %2 | by %3 | %4").arg(l_row.ipid, l_row.sanction, l_row.moderator, l_until);
        if (!l_row.data.isEmpty()) {
            l_line += QStringLiteral(" | ") + l_row.data;
        }
        l_session->printOut(l_line);
    }
    l_session->printOut(QStringLiteral("Lift one with /lift_sanction <ipid> <sanction> in game."));
}

void ServerContext::showDatabaseOverview()
{
    auto *l_session = akashi::ConsoleMenu::activeSession();
    if (!l_session) {
        return;
    }
    const QStringList l_lines = m_database_service->overview();
    for (const QString &l_line : l_lines) {
        l_session->printOut(l_line);
    }
}

ExitCode ServerContext::startListening()
{
    // The --check-config dry run wants every load and validation this
    // assembly performs; only the socket and the advertiser are skipped.
    if (QCoreApplication::arguments().contains(QStringLiteral("--check-config"))) {
        qCInfo(akashiServer) << "--check-config: skipping the socket and advertiser.";
    }
    else {
        QString bind_ip = m_server_settings->bind_ip();
        QHostAddress bind_addr;
        if (bind_ip == "all")
            bind_addr = QHostAddress::Any;
        else
            bind_addr = QHostAddress(bind_ip);
        if (bind_addr.protocol() != QAbstractSocket::IPv4Protocol && bind_addr.protocol() != QAbstractSocket::IPv6Protocol && bind_addr != QHostAddress::Any) {
            qCCritical(akashiServer) << bind_ip << "is an invalid IP address to listen on! Server not starting, check your config.";
            return ExitCode::InvalidBindAddress;
        }

        QStringList l_invalid_proxies;
        m_listener = new akashi::Listener(this);
        m_listener->setTrustedProxies(akashi::parseTrustedProxies(m_server_settings->trusted_proxies(), &l_invalid_proxies));
        m_listener->setMaxTextSize(MAX_TEXT_BYTES);
        for (const QString &l_proxy : std::as_const(l_invalid_proxies)) {
            qCWarning(akashiServer) << "Ignoring invalid trusted proxy entry:" << l_proxy;
        }
        connect(m_listener, &akashi::Listener::connected, this, &ServerContext::onConnected);
        if (!m_listener->listen(bind_addr, m_port)) {
            qCCritical(akashiServer) << "Server error:" << m_listener->lastError();
            return ExitCode::PortUnavailable;
        }
        qCInfo(akashiServer) << "Server listening on" << m_listener->port();

        // Construct modern advertiser if enabled in config
        server_publisher = new ServerPublisher(m_listener->port(), &m_player_directory, m_server_settings, this);
    }

    m_characters = akashi::CharacterList(akashi::readLines(configPath("characters.txt")));
    m_background_actions->setNames(akashi::readLines(configPath("backgrounds.txt")));

    // Seed the default floor's music catalog from music.json.
    auto l_music = akashi::config::loadMusicList(configPath("music.json"));
    akashi::Floor &l_default_floor = m_world->defaultFloor();
    l_default_floor.music_ordered = l_music.ordered;
    l_default_floor.approved_cdns = m_text_data.cdns;
    for (auto it = l_music.songs.constBegin(); it != l_music.songs.constEnd(); ++it) {
        l_default_floor.music_songs.insert(it.key(), {it.key(), it.value().first, it.value().second});
    }

    // The broadcaster exists before the world builds, so onAreaBuilt wires
    // every area the same way at startup and at runtime.
    m_arup_broadcaster = new akashi::ArupBroadcaster(this);
    m_arup_broadcaster->setOwnerFormatter(std::bind_front(&ServerContext::formatAreaOwner, this));
    connect(m_arup_broadcaster, &akashi::ArupBroadcaster::arupFloorBroadcast, this, &ServerContext::onArupFloorBroadcast);
    connect(m_arup_broadcaster, &akashi::ArupBroadcaster::arupUnicast, this, &ServerContext::unicast);

    m_world->buildFromConfig(QFileInfo(configPath("areas.json")).absoluteFilePath());

    reloadBanLists();

    connect(m_config_store, &akashi::ConfigStore::configReloaded, this, &ServerContext::reloadBackgrounds);
    // Text data must reload before the music floor (cdns feed into it).
    connect(m_config_store, &akashi::ConfigStore::configReloaded, this, &ServerContext::reloadTextData);
    connect(m_config_store, &akashi::ConfigStore::configReloaded, this, &ServerContext::reloadMusicFloor);
    connect(m_config_store, &akashi::ConfigStore::configReloaded, this, &ServerContext::reloadBanLists);
    connect(m_config_store, &akashi::ConfigStore::configReloaded, m_log_service, &akashi::LogService::reloadTemplates);
    connect(m_config_store, &akashi::ConfigStore::configReloaded, this, &ServerContext::reloadAclRoles);
    // Offers follow the roles on a settings reload: unlike rules, no
    // runtime edit can be resurrected by reapplying areas.json grants,
    // and permissions.json already re-reads here - the two halves of the
    // permission surface must never go stale through different doors.
    connect(m_config_store, &akashi::ConfigStore::configReloaded, this, &ServerContext::applyConfigGrants);
    connect(m_config_store, &akashi::ConfigStore::configReloaded, this, &ServerContext::reloadAuthLimits);
    connect(m_config_store, &akashi::ConfigStore::configReloaded, this, &ServerContext::warnOnAuthSystemChange);
    // Observers hear about the reload last, after core re-read everything.
    connect(m_config_store, &akashi::ConfigStore::configReloaded, this, &ServerContext::publishConfigReloaded);

    m_player_directory.setCapacity(m_server_settings->max_players());
    m_player_directory.setIdRest(FREED_ID_REST_MS);
    applyIdAssignment();
    connect(m_server_settings->id_assignment.notifier(), &akashi::SettingNotifier::changed, this, &ServerContext::applyIdAssignment);

    // Register the built-in permissions from the one catalog: the id,
    // the words the operator sees, and the two policy columns.
    for (const akashi::permission::CatalogEntry &l_entry : akashi::permission::catalog()) {
        m_permission_registry->registerPermission(
            {l_entry.id, l_entry.display_name, {}, l_entry.category, l_entry.restricted},
            QStringLiteral("core"));
    }

    // The user baseline: finishing the join handshake is the grant, a
    // declared server-scope everyone-offer instead of a resolver rule.
    // The one core-owned everyone-grant left - it covers only the
    // login-and-account door and packet dispatch, so authenticating
    // always works. Everything else, the speech-and-play baseline
    // included, comes from the everyone section (or the stock default)
    // through applyEveryoneBaseline, and a whitelist server may close
    // all of it.
    m_permission_registry->addGrant({akashi::permission::user, akashi::Audience::everyone(), akashi::GrantScope::Server, -1, QStringLiteral("core")});

    // The block sanctions stay masks - the model's one subtraction takes
    // exactly one act away, whatever grants it, staff grants included.
    m_permission_registry->registerSanctionMask(akashi::sanction::muted, akashi::permission::ic_chat, QStringLiteral("core"));
    m_permission_registry->registerSanctionMask(akashi::sanction::ooc_muted, akashi::permission::ooc_chat, QStringLiteral("core"));
    m_permission_registry->registerSanctionMask(akashi::sanction::dj_blocked, akashi::permission::change_music, QStringLiteral("core"));
    m_permission_registry->registerSanctionMask(akashi::sanction::wtce_blocked, akashi::permission::use_wtce, QStringLiteral("core"));

    // Which roles an actor wears here, and what a worn role holds. These
    // two answer for authentication, the simple-auth blanket and area
    // ownership together - three of the old grant sources.
    m_permission_registry->setRoleProvider(std::bind_front(&ServerContext::rolesWorn, this));
    m_permission_registry->setRoleHolds(std::bind_front(&ServerContext::roleHolds, this));

    // The one live fact left as a predicate. It answers about entering
    // and nothing else, so no other query pays for asking it.
    m_permission_registry->registerGrantSource(
        QStringLiteral("lock_state"), QStringLiteral("the area's lock"),
        std::bind_front(&ServerContext::offersLockPassage, this), QStringLiteral("core"),
        {akashi::permission::area_enter});

    akashi::commands::registerAreaCommands(*m_command_registry);
    akashi::commands::registerAuthenticationCommands(*m_command_registry);
    akashi::commands::registerModerationCommands(*m_command_registry);
    akashi::commands::registerCasingCommands(*m_command_registry);
    akashi::commands::registerMusicCommands(*m_command_registry);
    akashi::commands::registerRoleplayCommands(*m_command_registry);
    akashi::commands::registerMessagingCommands(*m_command_registry);
    akashi::commands::registerPluginCommands(*m_command_registry);
    akashi::commands::registerRuleCommands(*m_command_registry);
    // The command extensions apply after the plugins load, so they can
    // reach plugin commands too.

    return ExitCode::Ok;
}

// The case-manager keyring: a group in the roles file, worn as a role by
// whoever owns the area they are standing in.
static const QString cm_role_id = QStringLiteral("@cm");

// The roles an actor wears where they are standing. Authentication puts
// one on; owning the area puts the case-manager keyring on beside it, so
// a CM's powers arrive and leave with the owner list rather than through
// a bundle of synthesized grants.
QStringList ServerContext::rolesWorn(const akashi::PermissionQuery &f_query) const
{
    QStringList l_worn;
    if (f_query.is_authenticated) {
        // The simple-auth blanket is wearing SUPER - the hatch said out
        // loud, so /why names a role instead of a special case.
        l_worn << (f_query.auth_type == QStringLiteral("simple")
                       ? akashi::AclRolesHandler::SUPER_ID
                       : f_query.acl_role_id);
    }
    const akashi::Area *l_area = areaById(f_query.area_id);
    if (l_area && l_area->owners().contains(f_query.client_identity_id)) {
        l_worn << cm_role_id;
    }
    l_worn.removeAll(QString());
    return l_worn;
}

// What a worn role holds. Ordinary roles answer from the roles file,
// super included - that wildcard has exactly one implementation, in
// AclRole::canPerform. The case-manager keyring is a group rather than a
// role anyone logs into, so it answers from the compiled bundle.
bool ServerContext::roleHolds(const QString &f_role_id, const QString &f_permission) const
{
    if (f_role_id == cm_role_id) {
        return m_cm_powers.contains(f_permission);
    }
    return acl_roles_handler->roleById(f_role_id).canPerform(f_permission);
}

void ServerContext::refreshCmPowers()
{
    // The keyring an area's owners wear: the @cm group if the roles file
    // declares one, otherwise the stock bundle. The area.cm status rides
    // along, so being CM and being able to act as one arrive together.
    QStringList l_powers = acl_roles_handler->groupExists(cm_role_id)
                               ? acl_roles_handler->groupMembers(cm_role_id)
                               : akashi::permission::defaultCmPowers();
    l_powers << akashi::permission::area_cm;
    m_cm_powers = QSet<QString>(l_powers.begin(), l_powers.end());
}

// The lock's live answer: a free or spectatable area lets anyone in, a
// locked one lets in the people its invite list names. Staff pass
// through their role instead.
bool ServerContext::offersLockPassage(const akashi::PermissionQuery &f_query) const
{
    const akashi::Area *l_area = areaById(f_query.area_id);
    if (!l_area) {
        return false;
    }
    return l_area->lockState() != akashi::Area::LockState::Locked || l_area->invited().contains(f_query.client_identity_id);
}

// Turns one declaration into grant entries: the @group reference or
// single permission expanded, the audience parsed, every name checked
// against the catalog - unknowns warn loudly and are skipped, so a typo
// never loads as policy.
static QVector<akashi::Grant> compileGrantDeclaration(const akashi::config::GrantDeclaration &f_declaration,
                                                      akashi::GrantScope f_scope, int f_place_id, const QString &f_where,
                                                      const akashi::AclRolesHandler &f_roles,
                                                      const akashi::PermissionRegistry &f_registry)
{
    akashi::Audience l_audience;
    if (f_declaration.audience.compare(QStringLiteral("everyone"), Qt::CaseInsensitive) == 0) {
        l_audience = akashi::Audience::everyone();
    }
    else if (f_declaration.audience.compare(QStringLiteral("participants"), Qt::CaseInsensitive) == 0) {
        l_audience = akashi::Audience::participants();
    }
    else if (f_declaration.audience.startsWith(QStringLiteral("role:"), Qt::CaseInsensitive)) {
        l_audience = akashi::Audience::role(f_declaration.audience.mid(5));
    }
    else {
        qCWarning(akashiConfig) << f_where << "grants" << f_declaration.permission << "to unknown audience" << f_declaration.audience << R"(- use "everyone", "participants" or "role:<id>". The grant was skipped.)";
        return {};
    }

    QStringList l_permissions;
    if (f_declaration.permission.startsWith(QLatin1Char('@'))) {
        if (!f_roles.groupExists(f_declaration.permission)) {
            qCWarning(akashiConfig) << f_where << "grants unknown group" << f_declaration.permission << "- the grant was skipped.";
            return {};
        }
        l_permissions = f_roles.groupMembers(f_declaration.permission);
    }
    else if (const auto l_alias = akashi::permission::legacyAliases().constFind(f_declaration.permission.toLower());
             l_alias != akashi::permission::legacyAliases().constEnd()) {
        qCWarning(akashiConfig) << f_where << "grants" << f_declaration.permission << "by its legacy name - now" << l_alias->join(QStringLiteral(", ")) << "- update the file.";
        l_permissions = *l_alias;
    }
    else {
        l_permissions.append(f_declaration.permission.toLower());
    }

    // Parsing ends here; whether an offer may stand is the registry's
    // question, asked the same way at every door a grant comes through.
    QVector<akashi::Grant> l_grants;
    for (const QString &l_permission : std::as_const(l_permissions)) {
        const std::optional<akashi::Grant> l_admitted = f_registry.admit(
            {l_permission, l_audience, f_scope, f_place_id, QStringLiteral("config")}, f_where);
        if (l_admitted) {
            l_grants.append(*l_admitted);
        }
    }
    return l_grants;
}

void ServerContext::applyConfigGrants()
{
    // Config grants are replaced wholesale, like config rules: core and
    // runtime entries stay untouched. Every scope lives in the registry
    // now, so clearing them is one call instead of a walk over the world.
    m_permission_registry->removeGrantsByOwner(QStringLiteral("config"));

    const auto l_add = [this](const QVector<akashi::config::GrantDeclaration> &f_declarations, akashi::GrantScope f_scope, int f_place_id, const QString &f_where) {
        for (const akashi::config::GrantDeclaration &l_declaration : f_declarations) {
            const QVector<akashi::Grant> l_grants = compileGrantDeclaration(l_declaration, f_scope, f_place_id, f_where, *acl_roles_handler, *m_permission_registry);
            for (const akashi::Grant &l_grant : l_grants) {
                m_permission_registry->addGrant(l_grant);
            }
        }
    };
    // Areas of a floor that came from its own file have their grants there.
    const QStringList l_files = m_world->configFiles();
    for (const QString &l_file : l_files) {
        const akashi::config::AreaGrantsConfig l_config = akashi::config::loadAreaGrants(l_file);
        for (auto it = l_config.floor_grants.constBegin(); it != l_config.floor_grants.constEnd(); ++it) {
            const QVector<akashi::Floor> &l_floors = m_world->floors();
            const auto l_floor = std::find_if(l_floors.cbegin(), l_floors.cend(), [&](const akashi::Floor &f_floor) {
                return f_floor.config_name == it.key() && !f_floor.area_ids.isEmpty() && areaById(f_floor.area_ids.first())->configPlace().file == l_file;
            });
            if (l_floor == l_floors.cend()) {
                qCWarning(akashiConfig) << l_file << "declares grants for unknown floor" << it.key();
                continue;
            }
            l_add(it.value(), akashi::GrantScope::Floor, l_floor->id, QStringLiteral("floor ") + l_floor->name);
        }
        for (auto it = l_config.area_grants.constBegin(); it != l_config.area_grants.constEnd(); ++it) {
            const akashi::Area *l_area = m_world->areaFromConfig(l_file, it.key());
            if (!l_area) {
                qCWarning(akashiConfig) << l_file << "declares grants for unknown area" << it.key();
                continue;
            }
            l_add(it.value(), akashi::GrantScope::Area, l_area->id(), QStringLiteral("area ") + l_area->name());
        }
    }
}

void ServerContext::applyEveryoneBaseline()
{
    // The ordinary-operation baseline: the everyone section decides what a
    // joined person may do, or the stock default applies when no section
    // exists (a converted 1.9 file keeps stock behavior). Replaced
    // wholesale like config grants; the lifecycle floor stays core-owned
    // and untouchable from here. addGrant refuses the restricted acts and
    // the unknown names on the way in.
    m_permission_registry->removeGrantsByOwner(QStringLiteral("baseline"));
    const QStringList l_names = acl_roles_handler->everyoneBaseline().value_or(akashi::permission::defaultBaseline());
    for (const QString &l_name : l_names) {
        const std::optional<akashi::Grant> l_admitted = m_permission_registry->admit(
            {l_name, akashi::Audience::everyone(), akashi::GrantScope::Server, -1, QStringLiteral("baseline")},
            QStringLiteral("the everyone section"));
        if (l_admitted) {
            m_permission_registry->addGrant(*l_admitted);
        }
    }
}

void ServerContext::reconcilePermissions()
{
    // Everything that can change what the permission system knows runs
    // exactly this, in this order: the file first, then the keyring it
    // defines, then the offers compiled against the catalog, then the
    // quarantine over whatever is left.
    acl_roles_handler->loadFile(configPath("permissions.json"));
    refreshCmPowers();
    applyConfigGrants();
    applyEveryoneBaseline();
    validateRoles();
}

void ServerContext::validateRoles()
{
    const QStringList l_role_ids = acl_roles_handler->roleIds();
    for (const QString &l_role_id : l_role_ids) {
        const QSet<QString> l_permissions = acl_roles_handler->roleById(l_role_id).permissions();
        QStringList l_unknown;
        for (const QString &l_permission : l_permissions) {
            if (!m_permission_registry->isRegistered(l_permission)) {
                l_unknown << l_permission;
            }
        }
        if (!l_unknown.isEmpty()) {
            l_unknown.sort();
            qCCritical(akashiConfig) << "permissions: role" << l_role_id << "grants unknown permission(s)" << l_unknown.join(QStringLiteral(", ")) << "- the role is quarantined and grants nothing until the file is fixed.";
            acl_roles_handler->removeRole(l_role_id);
        }
    }
}

// The name of the place an offer stands in, so a dump reads "area
// Courtroom" rather than "area 3". Empty for server-scope offers.
QString ServerContext::placeName(const akashi::Grant &f_grant) const
{
    switch (f_grant.scope) {
    case akashi::GrantScope::Server:
        return {};
    case akashi::GrantScope::Floor:
        if (const akashi::Floor *l_floor = floorById(f_grant.place_id)) {
            return l_floor->name;
        }
        return {};
    case akashi::GrantScope::Area:
        if (const akashi::Area *l_area = areaById(f_grant.place_id)) {
            return l_area->name();
        }
        return {};
    }
    return {};
}

void ServerContext::printCompiledOffers() const
{
    QTextStream l_out(stdout);
    const auto l_sorted_rows = [this](const auto &f_grants) {
        QStringList l_rows;
        for (const akashi::Grant &l_grant : f_grants)
            l_rows << "  " + akashi::describeGrant(l_grant, placeName(l_grant));
        l_rows.sort();
        return l_rows;
    };

    l_out << "== Compiled offers ==\n";
    l_out << "Roles:\n";
    const QStringList l_role_ids = acl_roles_handler->roleIds();
    for (const QString &l_role_id : l_role_ids) {
        QStringList l_permissions(acl_roles_handler->roleById(l_role_id).permissions().begin(),
                                  acl_roles_handler->roleById(l_role_id).permissions().end());
        l_permissions.sort();
        l_out << "  " << l_role_id << ": " << (l_permissions.isEmpty() ? QStringLiteral("(nothing)") : l_permissions.join(QStringLiteral(", "))) << "\n";
    }
    l_out << "Groups:\n";
    const QStringList l_group_names = acl_roles_handler->groupNames();
    for (const QString &l_group : l_group_names) {
        QStringList l_members = acl_roles_handler->groupMembers(l_group);
        l_members.sort();
        l_out << "  @" << l_group << ": " << l_members.join(QStringLiteral(", ")) << "\n";
    }
    // One store, so the dump groups by what each offer says about itself
    // rather than by the container it was filed in.
    l_out << "Grants:\n";
    const QStringList l_rows = l_sorted_rows(m_permission_registry->grants());
    for (const QString &l_row : l_rows)
        l_out << l_row << "\n";
    l_out.flush();
}

QString ServerContext::formatAreaOwner(int f_owner_id)
{
    const akashi::ClientIdentity *l_owner = identityById(f_owner_id);
    if (!l_owner) {
        return {};
    }
    return QStringLiteral("[") + QString::number(l_owner->id()) + QStringLiteral("] ") + l_owner->character();
}

void ServerContext::onArupFloorBroadcast(const akashi::Packet &f_packet, int f_floor_id)
{
    const akashi::Floor *l_floor = floorById(f_floor_id);
    if (!l_floor)
        return;
    for (int l_aid : l_floor->area_ids) {
        broadcast(f_packet, l_aid);
    }
}

void ServerContext::applyIdAssignment()
{
    m_player_directory.setIdAssignment(m_server_settings->id_assignment() == "lowest"
                                           ? akashi::PlayerDirectory::IdAssignment::Lowest
                                           : akashi::PlayerDirectory::IdAssignment::LastFreed);
}

QVector<akashi::ClientSession *> ServerContext::sessions() const
{
    return m_player_directory.sessions();
}

void ServerContext::onConnected(akashi::Connection *f_connection)
{
    // A connection that died while queued emitted its signals before anyone
    // listened; without this check it would linger as a phantom client
    // forever, taking up a place with no connection left to tear it down.
    if (!f_connection->isOpen()) {
        f_connection->deleteLater();
        return;
    }

    // When the server is full, a client waiting on a reconnect gives up its
    // place first: a person actually arriving beats one who may come back.
    if (m_player_directory.isFull()) {
        akashi::ClientSession *l_waiting_client = nullptr;
        const QVector<akashi::ClientSession *> l_current_clients = m_player_directory.sessions();
        for (akashi::ClientSession *i_client : l_current_clients) {
            if (i_client->isWaitingForReconnect()) {
                l_waiting_client = i_client;
                break;
            }
        }
        if (l_waiting_client) {
            removeSession(l_waiting_client);
        }
    }

    // Too many players. Reject connection!
    // This also enforces the maximum playercount.
    if (m_player_directory.isFull()) {
        f_connection->send(akashi::Ao2Format().write(ao2::DisconnectToClient{.reason = "Maximum playercount has been reached."}.write()));
        connect(f_connection, &akashi::Connection::closed, f_connection, &QObject::deleteLater);
        f_connection->close();
        return;
    }

    int user_id = m_player_directory.takeId();
    akashi::ClientSession *client = new akashi::ClientSession(parts(), f_connection, user_id);

    bool is_at_multiclient_limit = false;
    client->calculateIpid();
    auto ban = db_manager->isIPBanned(client->ipid());
    bool is_banned = ban.first;
    // O(1) same-origin tally from the directory: the new client is not
    // filed yet, so +1 counts its own arrival. This replaces an O(N) scan
    // over every connected client that made a join storm O(N^2).
    int multiclient_count = m_player_directory.sameIpCount(client->remoteIp()) + 1;

    if (multiclient_count > m_server_settings->multiclient_limit() && !client->remoteIp().isLoopback())
        is_at_multiclient_limit = true;

    if (is_banned) {
        const QString ban_duration = ban.second.untilText(QStringLiteral("Permanently."));
        const QString l_reason = "Reason: " + ban.second.reason + "\nBan ID: " + QString::number(ban.second.id) + "\nUntil: " + ban_duration;
        client->write(ao2::DisconnectToClient{.reason = l_reason}.write());
    }
    if (is_banned || is_at_multiclient_limit) {
        m_player_directory.returnId(user_id);
        // The client is deleted once the connection reports its end, so the
        // rejection message still flushes; the connection bounds the wait.
        connect(f_connection, &akashi::Connection::closed, client, &QObject::deleteLater);
        f_connection->close();
        return;
    }

    QHostAddress l_remote_ip = client->remoteIp();
    if (l_remote_ip.protocol() == QAbstractSocket::IPv6Protocol) {
        l_remote_ip = parseToIPv4(l_remote_ip);
    }

    if (isIPBanned(l_remote_ip)) {
        client->write(ao2::DisconnectToClient{.reason = "Your IP has been banned by a moderator."}.write());
        m_player_directory.returnId(user_id);
        connect(f_connection, &akashi::Connection::closed, client, &QObject::deleteLater);
        f_connection->close();
        return;
    }

    m_player_directory.addSession(client);
    m_moderation->applyStoredSanctions(client);
    connect(client, &akashi::ClientSession::connectionClosed, this, std::bind_front(&ServerContext::onClientConnectionClosed, this, client));
    connect(client, &akashi::ClientSession::identityKnown, this, std::bind_front(&ServerContext::takeOldPlace, this, client));
    connect(client, &akashi::ClientSession::reconnectTimedOut, this, std::bind_front(&ServerContext::removeSession, this, client));

    // This is the infamous workaround for
    // tsuserver4. It should disable fantacrypt
    // completely in any client 2.4.3 or newer
    client->sendPacket(ao2::DecryptorToClient{}.write());
}

void ServerContext::takeOldPlace(akashi::ClientSession *f_returning)
{
    const QVector<akashi::ClientSession *> l_clients = m_player_directory.sessions();
    for (akashi::ClientSession *l_client : l_clients) {
        if (l_client != f_returning && l_client->isWaitingForReconnect() &&
            l_client->ipid() == f_returning->ipid() && l_client->hwid() == f_returning->hwid()) {
            m_movement_actions->takeOver(*l_client->active_identity, *f_returning->active_identity);
            l_client->cancelReconnectWait();
            removeSession(l_client);
            // Another one may belong to their second client.
            return;
        }
    }
}

void ServerContext::onClientConnectionClosed(akashi::ClientSession *f_client, akashi::DisconnectKind f_kind)
{
    // A lost connection may be a network problem the person comes right
    // back from: keep the client and its characters for the grace
    // period. A clean close, a client that never joined, or no grace
    // configured means removal right away.
    const int l_grace_seconds = m_server_settings->reconnect_grace();
    if (f_kind == akashi::DisconnectKind::Lost && l_grace_seconds > 0 && f_client->stage() == akashi::ClientSession::SessionStage::Joined) {
        f_client->waitForReconnect(l_grace_seconds);
        return;
    }
    removeSession(f_client);
}

QHostAddress ServerContext::parseToIPv4(QHostAddress f_remote_ip) const
{
    bool l_ok;
    QHostAddress l_remote_ip = f_remote_ip;
    QHostAddress l_temp_remote_ip = QHostAddress(f_remote_ip.toIPv4Address(&l_ok));
    if (l_ok) {
        l_remote_ip = l_temp_remote_ip;
    }
    return l_remote_ip;
}

akashi::CommandService *ServerContext::commandRegistry() const
{
    return m_command_registry;
}

akashi::ConsoleMenu *ServerContext::consoleMenu() const
{
    return m_console_menu;
}

akashi::PermissionRegistry *ServerContext::permissionRegistry() const
{
    return m_permission_registry;
}

akashi::TextFilterRegistry *ServerContext::textFilterRegistry() const
{
    return m_text_filter_registry;
}

akashi::RuleRegistry *ServerContext::ruleRegistry() const
{
    return m_rule_registry;
}

void ServerContext::reloadSettings()
{
    // Rules are deliberately not re-applied here: a reload must not undo
    // rule changes made at runtime. Rule edits in areas.json need a restart.
    m_config_store->reload();
    m_text_writer->setMode(textLogMode(loggingMode()));
    m_log_service->setLoggingMode(loggingMode());
}

void ServerContext::reloadBackgrounds()
{
    m_background_actions->setNames(akashi::readLines(configPath("backgrounds.txt")));
    // A character is known by its place in the list, and every client got the
    // list when it joined, so it cannot change under them.
    if (akashi::readLines(configPath("characters.txt")) != m_characters.names()) {
        qCWarning(akashiConfig) << "characters.txt has changed; the new list is used after a restart.";
    }
}

void ServerContext::reloadTextData()
{
    m_text_data.gimps = akashi::readLines(configPath("text/gimp.txt"));
    m_text_data.filters = akashi::readLines(configPath("text/filter.txt"));
    m_text_data.compiled_filters.clear();
    for (const QString &l_pattern : std::as_const(m_text_data.filters))
        m_text_data.compiled_filters.append(QRegularExpression(l_pattern, QRegularExpression::CaseInsensitiveOption));
    m_text_data.cdns = akashi::readLines(configPath("text/cdns.txt"));
    if (m_text_data.cdns.isEmpty())
        m_text_data.cdns = QStringList{"cdn.discord.com"};
    m_text_data.praises = akashi::readLines(configPath("text/praise.txt"));
    m_text_data.reprimands = akashi::readLines(configPath("text/reprimands.txt"));
    m_text_data.magic_8ball = akashi::readLines(configPath("text/8ball.txt"));
    m_medieval_parser = std::make_unique<MedievalParser>(configPath("text/autorp.json"));
}

void ServerContext::reloadMusicFloor()
{
    auto l_music = akashi::config::loadMusicList(configPath("music.json"));
    akashi::Floor &l_default_floor = m_world->defaultFloor();
    l_default_floor.music_ordered = l_music.ordered;
    l_default_floor.approved_cdns = m_text_data.cdns;
    l_default_floor.music_songs.clear();
    for (auto it = l_music.songs.constBegin(); it != l_music.songs.constEnd(); ++it) {
        l_default_floor.music_songs.insert(it.key(), {it.key(), it.value().first, it.value().second});
    }
    const QVector<akashi::Area *> l_areas = m_world->areas();
    for (akashi::Area *l_area : l_areas) {
        l_area->jukebox()->setFloorCatalog(&l_default_floor);
    }
}

void ServerContext::reloadBanLists()
{
    // Parse the ranges once here; the ban check runs on every connection.
    m_ipban_subnets.clear();
    const QStringList l_ranges = akashi::config::loadIpRangeBans(configPath("ipbans.json"));
    for (const QString &l_range : l_ranges) {
        const auto l_subnet = QHostAddress::parseSubnet(l_range);
        if (l_subnet.first.isNull()) {
            qCWarning(akashiConfig) << "Ignoring IP range ban that does not parse as a subnet:" << l_range;
            continue;
        }
        m_ipban_subnets.append(l_subnet);
    }
    m_banned_asns = akashi::config::loadBannedAsns(configPath("ipbans.json"));
    if (QFile::exists("storage/GeoLite2-ASN.mmdb")) {
        m_asn_reader.open("storage/GeoLite2-ASN.mmdb");
    }
    else if (!m_banned_asns.isEmpty()) {
        qCWarning(akashiConfig) << "ipbans.json bans" << m_banned_asns.size() << "ASNs, but storage/GeoLite2-ASN.mmdb does not exist. ASN bans are inactive.";
    }
}

void ServerContext::reloadAclRoles()
{
    reconcilePermissions();
}

void ServerContext::reloadAuthLimits()
{
    m_auth_throttle->setLimits(m_server_settings->max_login_attempts(),
                               m_server_settings->login_lockout_seconds());
}

void ServerContext::warnOnAuthSystemChange()
{
    if (configuredAuthSystemId() != m_authenticator_registry->activeId()) {
        qCWarning(akashiServer).noquote() << QStringLiteral("The auth setting now names \"%1\", but auth system changes take effect on restart; the server keeps running \"%2\".").arg(configuredAuthSystemId(), m_authenticator_registry->activeId());
    }
}

void ServerContext::publishConfigReloaded()
{
    publishEvent(akashi::ConfigReloadedEvent::id, {});
}

void ServerContext::broadcast(const akashi::Packet &packet, int area_index)
{
    m_broadcaster->toArea(packet, area_index);
}

void ServerContext::broadcast(const akashi::Packet &packet)
{
    m_broadcaster->toAll(packet);
}

void ServerContext::unicast(const akashi::Packet &f_packet, int f_identity_id)
{
    if (akashi::ClientIdentity *l_identity = identityById(f_identity_id)) {
        l_identity->sendPacket(f_packet);
    }
}

QList<akashi::ClientSession *> ServerContext::sessionsByIpid(QString ipid) const
{
    return m_player_directory.sessionsByIpid(ipid);
}

QList<akashi::ClientSession *> ServerContext::sessionsByHwid(QString f_hwid) const
{
    return m_player_directory.sessionsByHwid(f_hwid);
}

akashi::ClientSession *ServerContext::sessionById(int id) const
{
    return m_player_directory.sessionById(id);
}

akashi::ClientIdentity *ServerContext::identityById(int f_id) const
{
    return m_player_directory.identityById(f_id);
}

QList<akashi::ClientIdentity *> ServerContext::identities() const
{
    return m_player_directory.identities();
}

int ServerContext::playerCount() const
{
    return m_player_directory.joinedCount();
}

QStringList ServerContext::characters() const
{
    return m_characters.names();
}

int ServerContext::characterCount() const
{
    return m_characters.count();
}

int ServerContext::characterId(QString char_name) const
{
    return m_characters.idOf(char_name);
}

QVector<akashi::Area *> ServerContext::areas() const
{
    return m_world->areas();
}

akashi::LogService *ServerContext::logService() const
{
    return m_log_service;
}

void ServerContext::publishEvent(const QString &f_id, const QVariantMap &f_payload, int f_client_identity_id, int f_client_session_id)
{
    m_rule_registry->publish(f_id, f_payload, m_services, f_client_identity_id, f_client_session_id);
}

akashi::ServerParts ServerContext::parts()
{
    return {.world = m_world,
            .players = &m_player_directory,
            .broadcaster = m_broadcaster.get(),
            .characters = &m_characters,
            .settings = m_server_settings,
            .music_actions = m_music_actions.get(),
            .ic_chat_actions = m_ic_chat_actions.get(),
            .ooc_chat_actions = m_ooc_chat_actions.get(),
            .evidence_actions = m_evidence_actions.get(),
            .judge_actions = m_judge_actions.get(),
            .movement_actions = m_movement_actions.get(),
            .character_actions = m_character_actions.get(),
            .rules = m_rule_registry,
            .text_filters = m_text_filter_registry,
            .permissions = m_permission_registry,
            .commands = m_command_registry,
            .moderation = m_moderation.get(),
            .database = db_manager,
            .authenticators = m_authenticator_registry,
            .auth_throttle = m_auth_throttle,
            .log = m_log_service,
            .text_log = m_text_writer.get(),
            .area_updates = m_arup_broadcaster,
            .player_list = &m_player_list,
            .timer = timer,
            .packets = m_packets,
            .services = m_services};
}

akashi::Broadcaster *ServerContext::broadcaster() const
{
    return m_broadcaster.get();
}

akashi::CoreModerationService *ServerContext::moderation() const
{
    return m_moderation.get();
}

void ServerContext::refreshFloorClients(int f_floor_id)
{
    const QList<akashi::ClientIdentity *> l_identities = identities();
    for (akashi::ClientIdentity *l_identity : l_identities) {
        if (l_identity->session()->isJoined() && floorIdForArea(l_identity->areaId()) == f_floor_id) {
            l_identity->sendPacket(ao2::AreaListToClient{.names = l_identity->floorAreaNames()}.write());
            l_identity->sendFullArup();
        }
    }
}

void ServerContext::onPluginAboutToUnload(const QString &f_plugin_id)
{
    const QStringList l_owned = m_rule_registry->actionsOwnedBy(f_plugin_id);
    const QSet<QString> l_actions(l_owned.begin(), l_owned.end());

    int l_removed = 0;
    for (akashi::Floor &l_floor : m_world->floors()) {
        l_removed += akashi::RuleRegistry::removeRules(f_plugin_id, l_actions, l_floor.before_rules, l_floor.after_rules, l_floor.transform_rules);
    }
    const QVector<akashi::Area *> l_sweep_areas = m_world->areas();
    for (akashi::Area *l_area : l_sweep_areas) {
        l_removed += akashi::RuleRegistry::removeRules(f_plugin_id, l_actions, l_area->beforeRules(), l_area->afterRules(), l_area->transformRules());
        l_area->jukebox()->dropPolicyOf(f_plugin_id);
    }
    if (l_removed > 0) {
        qCInfo(akashiPlugins) << "Removed" << l_removed << "rule(s) that belonged to plugin" << f_plugin_id;
    }
}

// The rules an area or floor carries that belong in the config file: the
// ones config put there and the ones added by command.

// One area's settings and savable rules, in the shape areas.json reads.

QStringList ServerContext::musicList() const
{
    return m_world->defaultFloor().music_ordered;
}

DbManager *ServerContext::databaseManager() const
{
    return db_manager;
}

akashi::ServiceRegistry *ServerContext::services() const
{
    return m_services;
}

akashi::AclRolesHandler *ServerContext::aclRolesHandler() const
{
    return acl_roles_handler;
}

void ServerContext::removeSession(akashi::ClientSession *f_client)
{
    akashi::PlayerDisconnectedEvent l_event;
    l_event.client_session_id = f_client->sessionId();
    l_event.client_identity_id = f_client->active_identity->id();
    l_event.was_joined = f_client->isJoined();
    l_event.ipid = f_client->ipid();
    l_event.hwid = f_client->hwid();
    l_event.char_name = f_client->characterName();
    l_event.ooc_name = f_client->oocName();

    const bool l_was_joined = f_client->isJoined();
    m_player_directory.removeSession(f_client->sessionId());
    // Withdraw the client's presence while it is alive, then delete it - the
    // destructor never does the real teardown.
    f_client->leave();
    if (!l_was_joined) {
        // It may have taken over the areas of a lost connection already.
        m_movement_actions->giveUpAreas(*f_client->active_identity);
    }
    if (l_was_joined) {
        for (akashi::ClientIdentity *l_identity : std::as_const(f_client->identities)) {
            m_player_list.removeIdentity(l_identity);
        }
    }
    f_client->deleteLater();

    // The player is fully gone; plugins clean up whatever they keyed on them.
    publishEvent(akashi::PlayerDisconnectedEvent::id, akashi::eventToMap(l_event), l_event.client_identity_id, l_event.client_session_id);
}

bool ServerContext::isIPBanned(QHostAddress f_remote_IP)
{
    for (const auto &l_subnet : std::as_const(m_ipban_subnets)) {
        if (f_remote_IP.isInSubnet(l_subnet.first, l_subnet.second)) {
            return true;
        }
    }

    // The address is banned when the network it belongs to is owned by a banned ASN.
    const quint32 l_asn = m_asn_reader.asnForAddress(f_remote_IP);
    return l_asn != 0 && m_banned_asns.contains(l_asn);
}

akashi::ConfigStore *ServerContext::configStore() const { return m_config_store; }
ServerSettings *ServerContext::serverSettings() const { return m_server_settings; }

QString ServerContext::configPath(const QString &f_file) const
{
    return m_config_store ? m_config_store->filePath(f_file) : "config/" + f_file;
}

QString ServerContext::serverNickname() const
{
    return m_server_settings->nickname();
}

AuthType ServerContext::authType() const
{
    return m_server_settings->authType();
}

QString ServerContext::loggingMode() const
{
    return m_server_settings->loggingMode();
}

void ServerContext::setMotd(const QString &f_motd)
{
    m_server_settings->motd.set(f_motd);
}

QStringList ServerContext::gimpList() const { return m_text_data.gimps; }
QString ServerContext::randomPraise() const { return akashi::randomEntry(m_text_data.praises); }
QString ServerContext::randomReprimand() const { return akashi::randomEntry(m_text_data.reprimands); }
QStringList ServerContext::magic8BallAnswers() const { return m_text_data.magic_8ball; }

QStringList ServerContext::diceFaces(const QString &f_name) const
{
    return m_text_data.dice_faces.value(f_name);
}

ServerContext::ServerContext(QObject *parent) :
    QObject(parent)
{
}

ServerContext::~ServerContext()
{
    shutdown();
}

void ServerContext::shutdown()
{
    if (m_stage == Stage::Stopped) {
        return;
    }
    setStage(Stage::Draining);
    const QVector<akashi::ClientSession *> l_connected = m_player_directory.sessions();
    for (akashi::ClientSession *l_client : l_connected) {
        if (l_client->isJoined()) {
            l_client->sendServerMessage(QStringLiteral("The server is shutting down."));
        }
    }
    if (m_plugin_manager) {
        m_plugin_manager->shutdownAll();
    }
    for (akashi::ClientSession *l_client : l_connected) {
        l_client->closeSocket();
    }

    // Empty the roster first so no teardown broadcast writes to a neighbour
    // mid-destruction, then delete synchronously - a deleteLater posted here
    // never runs, because the event loop is already gone at this point.
    const QVector<akashi::ClientSession *> l_clients = m_player_directory.sessions();
    m_player_directory.clear();
    // Drop the observer's player pointers too: deleting the sessions below
    // destroys their ClientIdentity children, and the observer would otherwise be
    // left holding dangling references for the rest of its life.
    m_player_list.clear();
    qDeleteAll(l_clients);

    delete m_listener;
    m_listener = nullptr;
    // The registry holds the core systems, which read the settings and the
    // database; it goes before both.
    delete m_authenticator_registry;
    delete acl_roles_handler;
    delete db_manager;
    delete m_auth_throttle;
    delete m_command_registry;
    delete m_permission_registry;
    delete m_actions;
    delete m_rule_registry;
    delete m_text_filter_registry;
    delete m_server_settings;
    setStage(Stage::Stopped);
}

ServerContext::Stage ServerContext::stage() const
{
    return m_stage;
}

void ServerContext::setStage(Stage f_stage)
{
    if (m_stage == f_stage) {
        return;
    }
    m_stage = f_stage;
    Q_EMIT stageChanged(m_stage);
}

// --- The world and its client-facing wrappers ---

akashi::World *ServerContext::world() const
{
    return m_world;
}

akashi::Area *ServerContext::areaById(int f_area_id) const
{
    return m_world->areaById(f_area_id);
}

QString ServerContext::areaName(int f_area_id) const
{
    return m_world->areaName(f_area_id);
}

QStringList ServerContext::areaNames() const
{
    return m_world->areaNames();
}

int ServerContext::areaCount() const
{
    return m_world->areaCount();
}

int ServerContext::floorCount() const
{
    return m_world->floorCount();
}

const akashi::Floor *ServerContext::floorById(int f_floor_id) const
{
    return const_cast<const akashi::World *>(m_world) ? static_cast<const akashi::World *>(m_world)->floorById(f_floor_id) : nullptr;
}

akashi::Floor *ServerContext::floorById(int f_floor_id)
{
    return m_world->floorById(f_floor_id);
}

const akashi::Floor *ServerContext::floorByName(const QString &f_name) const
{
    return m_world->floorByName(f_name);
}

int ServerContext::floorIdForArea(int f_area_id) const
{
    return m_world->floorIdForArea(f_area_id);
}

QStringList ServerContext::floorNames() const
{
    return m_world->floorNames();
}

void ServerContext::applyConfigRules()
{
    m_world->applyConfigRules(QFileInfo(configPath("areas.json")).absoluteFilePath());
}

std::optional<QString> ServerContext::saveWorld()
{
    return m_world->save(QFileInfo(configPath("areas.json")).absoluteFilePath());
}

std::optional<QString> ServerContext::saveFloor(int f_floor_id)
{
    const akashi::Floor *l_floor = m_world->floorById(f_floor_id);
    if (!l_floor) {
        return QStringLiteral("There is no floor with that ID.");
    }
    const auto l_file_name = akashi::sanitizedFileName(QString(l_floor->name).replace(' ', '_'));
    if (!l_file_name) {
        return QStringLiteral("The floor's name does not work as a file name.");
    }
    return m_world->saveFloor(f_floor_id, QFileInfo(configPath("floors/" + *l_file_name + ".json")).absoluteFilePath());
}

std::optional<QString> ServerContext::loadFloor(const QString &f_name)
{
    const auto l_file_name = akashi::sanitizedFileName(QString(f_name).replace(' ', '_'));
    if (!l_file_name) {
        return QStringLiteral("That does not look like a floor name.");
    }
    const QString l_path = QFileInfo(configPath("floors/" + *l_file_name + ".json")).absoluteFilePath();
    if (!QFile::exists(l_path)) {
        return QStringLiteral("There is no saved floor named ") + f_name + QStringLiteral(".");
    }

    // Everyone on the floor keeps their place by area name where possible.
    struct Placement
    {
        akashi::ClientIdentity *identity;
        QString area_name;
    };
    QVector<Placement> l_placements;
    const akashi::Floor *l_existing = m_world->floorByName(f_name);
    if (l_existing) {
        const QList<akashi::ClientIdentity *> l_identities = identities();
        for (akashi::ClientIdentity *l_identity : l_identities) {
            if (l_identity->session()->isJoined() && m_world->floorIdForArea(l_identity->areaId()) == l_existing->id) {
                l_placements.append({l_identity, m_world->areaName(l_identity->areaId())});
            }
        }
    }

    int l_floor_id = -1;
    QVector<int> l_mapping;
    if (auto l_error = m_world->loadFloorFile(f_name, l_path, l_floor_id, l_mapping)) {
        return l_error;
    }
    applyAreaMapping(l_mapping);
    applyConfigGrants();

    const akashi::Floor *l_floor = m_world->floorById(l_floor_id);
    for (const Placement &l_placement : std::as_const(l_placements)) {
        int l_area_id = l_floor->area_ids.first();
        for (int l_candidate : std::as_const(l_floor->area_ids)) {
            if (m_world->areaName(l_candidate) == l_placement.area_name) {
                l_area_id = l_candidate;
            }
        }
        akashi::ClientIdentity *l_identity = l_placement.identity;
        l_identity->setAreaId(l_area_id);
        m_world->areaById(l_area_id)->enter(characterId(l_identity->character()), l_identity->id());
        l_identity->runAfterRule(akashi::AreaEvents::PlayerJoined,
                                 {{QStringLiteral("from_area"), -1}, {QStringLiteral("from_floor"), -1}});
    }
    for (int l_area_id : std::as_const(l_floor->area_ids)) {
        m_broadcaster->takenCharacters(*m_world->areaById(l_area_id));
    }
    return std::nullopt;
}

std::optional<QString> ServerContext::reloadWorld()
{
    // Pick up the file's current content, then refuse before any teardown
    // if it holds no usable world.
    m_config_store->reload();
    if (akashi::config::areaSections(*m_areas_ini).isEmpty()) {
        return QStringLiteral("areas.json defines no areas; the world stays as it is.");
    }

    // Everyone keeps their place by area name where possible.
    struct Placement
    {
        akashi::ClientIdentity *identity;
        QString area_name;
    };
    QVector<Placement> l_placements;
    const QList<akashi::ClientIdentity *> l_identities = identities();
    for (akashi::ClientIdentity *l_identity : l_identities) {
        if (l_identity->session()->isJoined()) {
            l_placements.append({l_identity, m_world->areaName(l_identity->areaId())});
        }
        else {
            l_identity->setAreaId(0);
        }
    }

    m_arup_broadcaster->clear();
    m_world->rebuild(QFileInfo(configPath("areas.json")).absoluteFilePath());
    // The numbers mean other places now.
    applyConfigGrants();

    for (const Placement &l_placement : std::as_const(l_placements)) {
        int l_area_id = m_world->areaNames().indexOf(l_placement.area_name);
        if (l_area_id < 0) {
            l_area_id = 0;
        }
        akashi::ClientIdentity *l_identity = l_placement.identity;
        l_identity->setAreaId(l_area_id);
        m_world->areaById(l_area_id)->enter(characterId(l_identity->character()), l_identity->id());
        // The join delivery catches the client up on the rebuilt area.
        l_identity->runAfterRule(akashi::AreaEvents::PlayerJoined,
                                 {{QStringLiteral("from_area"), -1}, {QStringLiteral("from_floor"), -1}});
    }
    const QVector<akashi::Area *> l_areas = m_world->areas();
    for (akashi::Area *l_area : l_areas) {
        m_broadcaster->takenCharacters(*l_area);
    }
    return std::nullopt;
}

int ServerContext::createArea(const QString &f_name, int f_floor_id)
{
    const int l_area_id = m_world->createArea(f_name, f_floor_id);
    if (l_area_id >= 0) {
        refreshFloorClients(f_floor_id);
    }
    return l_area_id;
}

int ServerContext::createFloor(const QString &f_name)
{
    return m_world->createFloor(f_name);
}

bool ServerContext::renameArea(int f_area_id, const QString &f_name)
{
    if (!m_world->renameArea(f_area_id, f_name)) {
        return false;
    }
    refreshFloorClients(m_world->floorIdForArea(f_area_id));
    return true;
}

bool ServerContext::renameFloor(int f_floor_id, const QString &f_name)
{
    if (!m_world->renameFloor(f_floor_id, f_name)) {
        return false;
    }
    refreshFloorClients(f_floor_id);
    return true;
}

std::optional<QString> ServerContext::removeArea(int f_area_id)
{
    const int l_floor_id = m_world->floorIdForArea(f_area_id);
    QVector<int> l_mapping;
    if (auto l_error = m_world->removeArea(f_area_id, l_mapping)) {
        return l_error;
    }
    applyAreaMapping(l_mapping);
    refreshFloorClients(l_floor_id);
    return std::nullopt;
}

std::optional<QString> ServerContext::removeFloor(int f_floor_id)
{
    QVector<int> l_mapping;
    if (auto l_error = m_world->removeFloor(f_floor_id, l_mapping)) {
        return l_error;
    }
    m_arup_broadcaster->removeFloor(f_floor_id);
    applyAreaMapping(l_mapping);
    QVector<int> l_floor_mapping;
    for (int l_old = 0; l_old <= m_world->floorCount(); ++l_old) {
        l_floor_mapping.append(l_old == f_floor_id ? -1 : l_old - (l_old > f_floor_id ? 1 : 0));
    }
    m_permission_registry->renumberPlaces(akashi::GrantScope::Floor, l_floor_mapping);
    for (int i = 0; i < m_world->floorCount(); ++i) {
        refreshFloorClients(i);
    }
    return std::nullopt;
}

void ServerContext::applyAreaMapping(const QVector<int> &f_mapping)
{
    m_permission_registry->renumberPlaces(akashi::GrantScope::Area, f_mapping);
    const QList<akashi::ClientIdentity *> l_identities = identities();
    for (akashi::ClientIdentity *l_identity : l_identities) {
        const int l_old = l_identity->areaId();
        if (l_old >= 0 && l_old < f_mapping.size() && f_mapping[l_old] != l_old) {
            // Only somebody who is still joining can be bound for an area that
            // was removed.
            l_identity->setAreaId(std::max(f_mapping[l_old], 0));
        }
    }
}

void ServerContext::onAreaBuilt(akashi::Area *f_area)
{
    connect(f_area->jukebox(), &akashi::Jukebox::musicListChanged, this, std::bind_front(&ServerContext::onJukeboxMusicListChanged, this, f_area));
    connect(f_area->jukebox(), &akashi::Jukebox::songStarted, this, std::bind_front(&ServerContext::onJukeboxSongStarted, this, f_area));
    if (m_arup_broadcaster) {
        m_arup_broadcaster->addArea(f_area, f_area->floorId());
    }
}

void ServerContext::onJukeboxMusicListChanged(akashi::Area *f_area)
{
    broadcast(ao2::SongListToClient{.songs = f_area->jukebox()->resolvedList()}.write(), f_area->id());
}

void ServerContext::onJukeboxSongStarted(akashi::Area *f_area, const akashi::JukeboxSong &f_song)
{
    const akashi::Song l_song{.song = f_song.real_name, .source = akashi::music::Source::Jukebox, .title = f_song.name};
    const akashi::Outcome l_outcome = m_music_actions->play(akashi::Actor::server(QStringLiteral("Jukebox")), f_area->id(), l_song);
    if (!l_outcome.is_done) {
        qCInfo(akashiServer).noquote() << "The jukebox could not play" << f_song.name << "in" << f_area->name() + ":" << l_outcome.text;
    }
}

void ServerContext::onAreaAboutToBeRemoved(akashi::Area *f_area)
{
    if (m_arup_broadcaster) {
        m_arup_broadcaster->removeArea(f_area);
    }
}
