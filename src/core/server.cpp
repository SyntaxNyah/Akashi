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

#include "core/server.h"

#include "akashi/log_event.h"
#include "akashi/logging_categories.h"
#include "connection/listener.h"
#include "core/actions/area_actions.h"
#include "core/actions/background_actions.h"
#include "core/actions/character_actions.h"
#include "core/actions/evidence_actions.h"
#include "core/actions/ic_chat_actions.h"
#include "core/actions/judge_actions.h"
#include "core/actions/movement_actions.h"
#include "core/actions/music_actions.h"
#include "core/actions/notecard_actions.h"
#include "core/actions/ooc_chat_actions.h"
#include "core/actions/testimony_actions.h"
#include "core/actions/timer_actions.h"
#include "core/area_overview.h"
#include "core/arup_broadcaster.h"
#include "core/auth_throttle.h"
#include "core/authenticator_registry.h"
#include "core/broadcaster.h"
#include "core/client_identity.h"
#include "core/client_login.h"
#include "core/client_session.h"
#include "core/command_service.h"
#include "core/config_service.h"
#include "core/console_menu.h"
#include "core/core_authenticators.h"
#include "core/core_rules.h"
#include "core/core_text_filters.h"
#include "core/database_service.h"
#include "core/database_tasks.h"
#include "core/discord_hook.h"
#include "core/events.h"
#include "core/ipid.h"
#include "core/list_sender.h"
#include "core/log_service.h"
#include "core/login_setup.h"
#include "core/moderation_service.h"
#include "core/network_service.h"
#include "core/permission_registry.h"
#include "core/permission_setup.h"
#include "core/scheduler.h"
#include "core/server_database.h"
#include "core/server_plugins.h"
#include "core/server_publisher.h"
#include "core/server_settings.h"
#include "core/setting_pages.h"
#include "core/text_filter_registry.h"
#include "core/world_editor.h"
#include "log/text_log_writer.h"
#include "packets/packet_service.h"
#include "plugins/plugin_manager.h"
#include "plugins/service_registry.h"
#include "protocol/ao2/chat.h"
#include "protocol/ao2/handshake.h"
#include "protocol/ao2/moderation.h"
#include "protocol/ao2/music.h"
#include "protocol/ao2/players.h"
#include "protocol/ao2_format.h"
#include "protocol/packet.h"
#include "server_commands/area_commands.h"
#include "server_commands/argument_lists.h"
#include "server_commands/argument_types.h"
#include "server_commands/authentication_commands.h"
#include "server_commands/ban_commands.h"
#include "server_commands/casing_commands.h"
#include "server_commands/character_commands.h"
#include "server_commands/charcurse_commands.h"
#include "server_commands/chat_commands.h"
#include "server_commands/config_commands.h"
#include "server_commands/help_commands.h"
#include "server_commands/music_commands.h"
#include "server_commands/pair_commands.h"
#include "server_commands/permission_commands.h"
#include "server_commands/plugin_commands.h"
#include "server_commands/roleplay_commands.h"
#include "server_commands/rule_commands.h"
#include "server_commands/sanction_commands.h"
#include "server_commands/server_commands.h"
#include "server_commands/world_commands.h"
#include "server_packets/casing_packets.h"
#include "server_packets/chat_packets.h"
#include "server_packets/evidence_packets.h"
#include "server_packets/handshake_packets.h"
#include "server_packets/ic_packets.h"
#include "server_packets/join_packets.h"
#include "server_packets/judge_packets.h"
#include "server_packets/modcall_packets.h"
#include "server_packets/moderation_packets.h"
#include "server_packets/music_packets.h"
#include "settings/setting_notifier.h"
#include "shared/files.h"
#include "shared/thread_assert.h"
#include "world/area.h"
#include "world/config_loading.h"
#include "world/floor.h"
#include "world/jukebox.h"
#include "world/rule_registry.h"
#include "world/world.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QSet>

#include <algorithm>
#include <functional>
#include <utility>

namespace akashi {

// The most bytes one text from a client may have.
static const quint64 MAX_TEXT_BYTES = 30720;

// Long enough for a moderator to look at what somebody did and type a command
// with their ID, without hitting a newcomer.
static const int FREED_ID_REST_MS = 120000;

// What the text log writes in each logging mode. Anything else, like "modcall"
// or a plugin's mode, leaves it to write reports only.
static TextLogWriter::Mode textLogMode(const QString &f_logging_mode)
{
    if (f_logging_mode == QStringLiteral("full")) {
        return TextLogWriter::Mode::OneFile;
    }
    if (f_logging_mode == QStringLiteral("fullarea")) {
        return TextLogWriter::Mode::FilePerGroup;
    }
    return TextLogWriter::Mode::Off;
}

static bool fileExists(const QFileInfo &f) { return f.exists() && f.isFile(); }
static bool dirExists(const QFileInfo &f) { return f.exists() && f.isDir(); }

static bool verifyServerConfig(ConfigStore *f_store, ServerSettings *f_settings)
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

static int resolveServerPort(ConfigStore *f_store, ServerSettings *f_settings)
{
    if (f_store->settings("config")->contains("Options/webao_port")) {
        qWarning("webao_port is deprecated, use port instead");
        return f_settings->webao_port();
    }
    return f_settings->port();
}

// Reads and checks everything, but lets nobody in.
static bool isCheckOnly() { return QCoreApplication::arguments().contains(QStringLiteral("--check-config")); }

Server::Server(QObject *parent) :
    QObject(parent)
{}

Server::~Server() { shutdown(); }

void Server::setStage(Stage f_stage)
{
    if (m_stage != f_stage) {
        m_stage = f_stage;
        Q_EMIT stageChanged(m_stage);
    }
}

QString Server::configPath(const QString &f_file) const { return m_config_store->filePath(f_file); }

ExitCode Server::start()
{
    AKASHI_ASSERT_THREAD_AFFINITY();
    setStage(Stage::Configuring);
    auto *l_config_service = new ConfigService(ConfigStore::resolveRootPath(), this);
    m_config_store = l_config_service;

    auto l_server_settings = new ServerSettings(m_config_store);
    const bool l_valid = l_server_settings->declare();
    if (l_valid) {
        convertWebaoEnable(*m_config_store);
    }

    // The roles file lives at permissions.json now; a leftover acl_roles
    // file (INI or JSON) migrates itself once and stays behind as a backup.
    m_config_store->migrateConfigFile(QStringLiteral("acl_roles"), QStringLiteral("json"), QStringLiteral("permissions"));
    // The aliases that an owner gave the commands, from the 1.x file.
    m_config_store->migrateConfigFile(QStringLiteral("command_extensions"), QStringLiteral("json"));

    if (!l_valid || !verifyServerConfig(m_config_store, l_server_settings)) {
        qCCritical(akashiServer) << "The server configuration is invalid!";
        delete l_server_settings;
        return ExitCode::InvalidConfig;
    }

    m_database_service = new DatabaseService(QStringLiteral("data"), this);
    if (!m_database_service->open(m_config_store->filePath("akashi.db"))) {
        delete l_server_settings;
        return ExitCode::DatabaseError;
    }

    m_services = new ServiceRegistry(this);
    m_services->registerService(std::make_shared<NetworkService>());
    m_services->registerService(std::shared_ptr<ConfigService>(l_config_service, [](auto *) {}));
    m_services->registerService(std::shared_ptr<DatabaseService>(m_database_service, [](auto *) {}));

    m_packets = std::make_shared<PacketService>();
    m_services->registerService(m_packets);

    m_port = resolveServerPort(m_config_store, l_server_settings);
    // buildCore constructs its own settings object.
    delete l_server_settings;

    buildCore();
    if (!m_database->isReady()) {
        qCCritical(akashiServer) << "The database could not be updated for this version. Server not starting; the messages above say what failed.";
        return ExitCode::DatabaseError;
    }
    setStage(Stage::ServicesConstructed);

    const ExitCode l_code = listen();
    if (l_code != ExitCode::Ok) {
        return l_code;
    }
    loadContent();
    connectReload();
    registerCommands();
    registerPackets();

    connect(m_database_service, &DatabaseService::maintenanceTriggered, m_log_service, &Log::runMaintenance);
    m_database_tasks->schedule();
    m_database_tasks->addTo(*m_console_menu);
    m_moderation->armStoredSanctions();
    setStage(Stage::ContentLoaded);

    startPlugins();
    setStage(Stage::PluginsLoaded);

    // After the plugins, because one of them can provide the way to log in. The
    // port is open already, but nobody is let in before this function is done.
    if (!m_login_setup->choose()) {
        return ExitCode::InvalidConfig;
    }
    // Looking at the configuration must not create an account or write into it.
    if (!isCheckOnly()) {
        m_login_setup->createFirstLogin();
    }

    setStage(Stage::Listening);
    setStage(Stage::Running);
    return ExitCode::Ok;
}

void Server::buildCore()
{
    m_settings = new ServerSettings(m_config_store);

    m_texts = TextData::read(*m_config_store);

    m_database = new ServerDatabase(m_database_service->database());
    m_roles = new AclRolesHandler(this);

    m_permissions = new PermissionRegistry;
    m_rules = new RuleRegistry;

    m_scheduler = new Scheduler(this);
    m_services->registerService(std::shared_ptr<Scheduler>(m_scheduler, [](auto *) {}));

    auto l_network_service = m_services->resolve<NetworkService>(QStringLiteral("akashi.network"));
    auto *l_discord_hook = new DiscordHook(l_network_service ? l_network_service->networkManager() : nullptr, this);
    m_services->registerService(std::shared_ptr<DiscordHook>(l_discord_hook, [](auto *) {}));

    m_world = new World(m_rules, m_config_store->settings(QStringLiteral("areas")), this);
    m_services->registerService(std::shared_ptr<World>(m_world, [](auto *) {}));
    m_services->registerService(std::shared_ptr<PlayerDirectory>(&m_players, [](auto *) {}));
    connect(m_world, &World::areaBuilt, this, &Server::onAreaBuilt);
    connect(m_world, &World::areaAboutToBeRemoved, this, &Server::onAreaAboutToBeRemoved);

    m_text_filters = new TextFilterRegistry;

    m_core_text_filters = std::make_unique<CoreTextFilters>(m_texts);
    m_core_text_filters->loadMedievalWords(configPath("text/autorp.json"));
    m_core_text_filters->registerIn(*m_text_filters);

    m_auth_throttle = new AuthThrottle(m_settings->max_login_attempts(),
                                       m_settings->login_lockout_seconds());

    // Every authentication system the server could run; plugins add their
    // own before the launch-time resolution picks the one active system.
    m_logins = new AuthenticatorRegistry;
    m_logins->registerAuthenticator(
        std::make_shared<PasswordAuthenticator>(m_settings), QStringLiteral("core"));
    m_logins->registerAuthenticator(
        std::make_shared<UsernameAuthenticator>(m_database->accounts), QStringLiteral("core"));

    m_log_service = new LogService(m_config_store, m_settings->logbuffer(), this);

    m_text_writer = std::make_shared<TextLogWriter>(m_log_service, textLogMode(m_settings->loggingMode()), QStringLiteral("logs"));
    m_log_service->addWriter(m_text_writer, QStringLiteral("core"));

    m_services->registerService(std::shared_ptr<PermissionRegistry>(m_permissions, [](auto *) {}));
    m_services->registerService(std::shared_ptr<LogService>(m_log_service, [](auto *) {}));
    m_services->registerService(std::shared_ptr<TextFilterRegistry>(m_text_filters, [](auto *) {}));
    m_services->registerService(std::shared_ptr<RuleRegistry>(m_rules, [](auto *) {}));
    m_events = std::make_shared<Events>(*m_world);
    m_services->registerService(m_events);
    m_actions = new Actions(*m_world, m_players, *m_log_service);
    m_services->registerService(std::shared_ptr<Actions>(m_actions, [](auto *) {}));
    m_services->registerService(std::shared_ptr<AuthenticatorRegistry>(m_logins, [](auto *) {}));

    m_area_updates = new ArupBroadcaster(this);
    m_area_updates->setOwnerFormatter(std::bind_front(&Server::formatAreaOwner, this));
    connect(m_area_updates, &ArupBroadcaster::arupFloorBroadcast, this, &Server::onAreaUpdate);
    m_area_overview = std::make_unique<AreaOverview>(*m_world, m_players, *m_area_updates, *m_settings);
    createActions();
    addCoreRules({.players = &m_players, .world = m_world, .characters = &m_characters, .text_filters = m_text_filters, .broadcaster = m_broadcaster.get(), .settings = m_settings}, *m_rules);
    m_console_menu = new ConsoleMenu({.players = &m_players, .world = m_world, .broadcaster = m_broadcaster.get(), .services = m_services, .config = m_config_store, .settings = m_settings, .authenticators = m_logins, .accounts = &m_database->accounts, .roles = m_roles}, this);
    m_services->registerService(std::shared_ptr<ConsoleMenu>(m_console_menu, [](auto *) {}));
    m_moderation = std::make_shared<CoreModerationService>(*m_database, m_players, m_characters, *m_scheduler, *m_log_service, *m_events);
    m_services->registerService(m_moderation);

    m_commands = new CommandService({.players = &m_players, .moderation = m_moderation.get(), .broadcaster = m_broadcaster.get(), .actions = m_actions, .settings = m_settings, .services = m_services});
    m_services->registerService(std::shared_ptr<CommandService>(m_commands, [](auto *) {}));
    commands::registerArgumentTypes(*m_commands);
    m_setting_pages = std::make_unique<SettingPages>(*m_config_store, *m_commands);
    m_lists = new ListSender(this);
    m_permissions->setGrantsChanged(std::bind_front(&ListSender::checkEverybody, m_lists));
    connect(m_config_store, &ConfigStore::valueChanged, m_lists, &ListSender::checkEverybody);
    connect(m_config_store, &ConfigStore::configReloaded, m_lists, &ListSender::checkEverybody);
    // What the page of an area shows.
    for (const char *l_action : {"change_area_setting", "change_area_message", "change_background", "change_background_side", "change_document", "change_evidence_access", "change_lock", "change_status"}) {
        m_actions->addDone(l_action, 0, [this](const ActionInfo &f_info) { m_lists->checkArea(f_info.area_id); }, QStringLiteral("core"));
    }

    m_login = std::make_unique<ClientLogin>(*m_logins, *m_auth_throttle, *m_log_service, *m_settings);
    m_login_setup = std::make_unique<LoginSetup>(*m_settings, *m_config_store, *m_logins, m_database->accounts);
    m_permission_setup = std::make_unique<PermissionSetup>(*m_permissions, *m_roles, *m_world, *m_config_store);
    m_world_editor = std::make_unique<WorldEditor>(*m_world, m_players, *m_broadcaster, *m_movement_actions, *m_area_updates, *m_config_store, *m_permissions, *m_permission_setup);
    m_database_tasks = std::make_unique<DatabaseTasks>(*m_database_service, *m_database, *m_scheduler, *m_settings, m_players);
}

void Server::createActions()
{
    // Those that others use come first.
    m_music_actions = std::make_unique<MusicActions>(*m_actions, *m_world);
    m_background_actions = std::make_unique<BackgroundActions>(*m_actions, *m_music_actions, *m_config_store, *m_settings);
    m_pair_groups = std::make_unique<PairGroups>(m_players, *m_settings);
    m_ic_chat_actions = std::make_unique<IcChatActions>(*m_actions, m_players, *m_text_filters, *m_settings, *m_pair_groups, m_message_floodguard);
    m_ooc_chat_actions = std::make_unique<OocChatActions>(*m_actions, *m_world, m_players, *m_text_filters, *m_settings);
    m_evidence_actions = std::make_unique<EvidenceActions>(*m_actions, m_players);
    m_area_actions = std::make_unique<AreaActions>(*m_actions, m_players, *m_settings);
    m_notecard_actions = std::make_unique<NotecardActions>(*m_actions, *m_settings);
    m_testimony_actions = std::make_unique<TestimonyActions>(*m_actions, *m_settings);
    m_timer_actions = std::make_unique<TimerActions>(*m_actions, *m_world);
    m_judge_actions = std::make_unique<JudgeActions>(*m_actions, m_players);
    m_broadcaster = std::make_unique<Broadcaster>(*m_world, m_players, m_characters);
    m_movement_actions = std::make_unique<MovementActions>(*m_actions, m_players, *m_world, m_characters, *m_events, *m_area_overview, *m_broadcaster, *m_settings);
    m_character_actions = std::make_unique<CharacterActions>(*m_actions, m_players, m_characters, *m_broadcaster);
}

ExitCode Server::listen()
{
    if (isCheckOnly()) {
        qCInfo(akashiServer) << "--check-config: skipping the socket and advertiser.";
        return ExitCode::Ok;
    }
    QString bind_ip = m_settings->bind_ip();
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
    m_listener = new Listener(this);
    m_listener->setTrustedProxies(parseTrustedProxies(m_settings->trusted_proxies(), &l_invalid_proxies), m_settings->proxy_header().trimmed().toLatin1());
    connect(m_listener, &Listener::proxyHeaderUnsure, this, [] {
        qCWarning(akashiServer) << "Your proxy sends x-real-ip but not x-forwarded-for, so a client could make up its address. Set proxy_header to x-real-ip in config.json and restart.";
    });
    m_listener->setMaxTextSize(MAX_TEXT_BYTES);
    for (const QString &l_proxy : std::as_const(l_invalid_proxies)) {
        qCWarning(akashiServer) << "Ignoring invalid trusted proxy entry:" << l_proxy;
    }
    connect(m_listener, &Listener::connected, this, &Server::onConnected);
    if (!m_listener->listen(bind_addr, m_port)) {
        qCCritical(akashiServer) << "Server error:" << m_listener->lastError();
        return ExitCode::PortUnavailable;
    }
    qCInfo(akashiServer) << "Server listening on" << m_listener->port();

    // Construct modern advertiser if enabled in config
    m_publisher = new ServerPublisher(m_listener->port(), &m_players, m_settings, this);
    return ExitCode::Ok;
}

void Server::loadContent()
{
    m_characters = CharacterList(readLines(configPath("characters.txt")));
    m_background_actions->setNames(readLines(configPath("backgrounds.txt")));
    readMusic();
    m_world->buildFromConfig(QFileInfo(configPath("areas.json")).absoluteFilePath());
    m_network_bans.load(configPath("ipbans.json"));

    m_players.setCapacity(m_settings->max_players());
    m_players.setIdRest(FREED_ID_REST_MS);
    applyIdAssignment();
    connect(m_settings->id_assignment.notifier(), &SettingNotifier::changed, this, &Server::applyIdAssignment);

    m_permission_setup->registerCorePermissions();
}

// What happens when the files are read again, in this order. The area rules are
// left alone, because somebody may have changed them with a command; those have
// /reloadrules.
void Server::connectReload()
{
    const auto l_limit_logins = [this] { m_auth_throttle->setLimits(m_settings->max_login_attempts(), m_settings->login_lockout_seconds()); };
    connect(m_settings->max_login_attempts.notifier(), &SettingNotifier::changed, this, l_limit_logins);
    connect(m_settings->login_lockout_seconds.notifier(), &SettingNotifier::changed, this, l_limit_logins);
    connect(m_settings->logging.notifier(), &SettingNotifier::changed, this, &Server::applyLoggingMode);

    const auto l_then = [this](auto f_function) { connect(m_config_store, &ConfigStore::configReloaded, this, f_function); };
    l_then(&Server::reloadBackgrounds);
    // The texts have the addresses that songs may come from.
    l_then(&Server::reloadTexts);
    l_then([this] {
        readMusic();
        const QVector<Area *> l_areas = m_world->areas();
        for (const Area *l_area : l_areas) {
            l_area->jukebox()->setFloorCatalog(&m_world->defaultFloor());
        }
    });
    l_then([this] { m_network_bans.load(configPath("ipbans.json")); });
    l_then([this] { m_log_service->reloadTemplates(); });
    l_then(&Server::reloadPermissions);
    l_then([this] { m_login_setup->warnAboutChange(); });
    // Plugins hear of it last.
    l_then([this] { m_events->tell(ConfigReloadedEvent{}, Actor()); });
}

void Server::registerCommands()
{
    using namespace commands;
    const auto l_add = [this](const auto &f_commands) {
        f_commands->registerIn(*m_commands);
        m_core_handlers.append(f_commands);
    };
    const auto l_group = [this](const char *f_section, const char *f_title, const char *f_icon) {
        m_commands->groupNewCommands({.title = QString::fromLatin1(f_title), .icon = QString::fromLatin1(f_icon), .section = QString::fromLatin1(f_section)});
    };
    l_add(std::make_shared<ChatCommands>(*m_ooc_chat_actions, *m_world));
    l_group("Courtroom", "Chat", "chat");
    l_add(std::make_shared<CharacterCommands>(*m_character_actions, m_players, m_characters));
    l_group("Courtroom", "Characters", "person");
    l_add(std::make_shared<PairCommands>(*m_pair_groups));
    l_group("Courtroom", "Pair groups", "people");
    l_add(std::make_shared<RoleplayCommands>(*m_notecard_actions, *m_timer_actions, *m_world, *m_settings, *m_broadcaster, m_texts));
    l_group("Courtroom", "Dice and roleplay", "dice");
    l_add(std::make_shared<CasingCommands>(*m_area_actions, *m_evidence_actions, *m_testimony_actions));
    l_group("Courtroom", "Case", "scales");
    l_add(std::make_shared<MusicCommands>(*m_area_actions, *m_music_actions));
    l_group("Courtroom", "Music", "note");
    l_add(std::make_shared<AreaCommands>(*m_area_actions, *m_background_actions, *m_movement_actions, m_players, *m_world));
    l_group("Areas", "This area", "home");
    l_add(std::make_shared<WorldCommands>(*m_world, *m_world_editor));
    l_group("Areas", "Floors and areas", "grid");
    l_add(std::make_shared<RuleCommands>(*m_world, *m_world_editor, *m_permission_setup, *m_rules, *m_actions, *m_log_service));
    l_group("Areas", "Rules", "list");
    l_add(std::make_shared<SanctionCommands>(m_players, m_database->sanctions, *m_settings, *m_moderation, m_texts));
    l_add(std::make_shared<CharcurseCommands>(*m_character_actions, *m_settings, *m_broadcaster, m_characters, *m_moderation));
    l_group("Moderation", "Sanctions", "gag");
    l_add(std::make_shared<BanCommands>(m_players, m_database->bans, *m_settings, *m_moderation));
    l_group("Moderation", "Kicks and bans", "hammer");
    l_add(std::make_shared<AuthenticationCommands>(*m_logins, m_database->accounts, *m_roles, *m_settings));
    l_add(std::make_shared<PermissionCommands>(m_players, *m_world, *m_roles, *m_commands, *m_permissions, *m_permission_setup));
    l_group("Server", "Accounts", "shield");
    l_add(std::make_shared<HelpCommands>(*m_world, *m_commands));
    l_add(std::make_shared<ServerCommands>(m_players, *m_settings, *m_broadcaster, *m_config_store));
    l_add(std::make_shared<ConfigCommands>(*m_config_store, *m_setting_pages, *m_log_service));
    registerPluginCommands(*m_commands);
    l_group("Server", "Server", "gear");
    registerArgumentLists(*m_commands, {.roles = *m_roles, .accounts = m_database->accounts, .actions = *m_actions, .backgrounds = *m_background_actions, .config = *m_config_store, .pair_groups = *m_pair_groups, .rules = *m_rules, .services = *m_services, .texts = m_texts, .world = *m_world});
}

void Server::registerPackets()
{
    using namespace packets;
    const auto l_add = [this](const auto &f_packets) {
        f_packets->registerIn(m_packets->handlers());
        m_core_handlers.append(f_packets);
    };
    l_add(std::make_shared<HandshakePackets>(*m_settings, m_characters, *m_world, m_players, m_database->bans, *m_logins, *m_moderation, *m_pair_groups, *m_log_service));
    l_add(std::make_shared<JoinPackets>(*m_settings, m_characters, *m_world, m_players, *m_area_overview, *m_broadcaster, *m_area_updates, m_player_list, *m_movement_actions, *m_character_actions));
    l_add(std::make_shared<ChatPackets>(*m_settings, *m_ooc_chat_actions, *m_commands, *m_setting_pages, *m_lists, *m_text_filters, *m_login, *m_log_service));
    l_add(std::make_shared<IcPackets>(*m_ic_chat_actions, *m_pair_groups));
    l_add(std::make_shared<EvidencePackets>(*m_evidence_actions));
    l_add(std::make_shared<MusicPackets>(*m_music_actions, *m_movement_actions, *m_world));
    l_add(std::make_shared<JudgePackets>(*m_judge_actions));
    l_add(std::make_shared<CasingPackets>(m_players));
    l_add(std::make_shared<ModerationPackets>(*m_settings, m_players, *m_logins, *m_moderation, *m_login));
    l_add(std::make_shared<ModcallPackets>(*m_settings, m_players, *m_log_service, *m_text_writer, *m_events));
}

void Server::startPlugins()
{
    const QString l_plugin_dir = QDir(m_config_store->rootPath()).absoluteFilePath(QStringLiteral("../plugins"));
    m_plugin_manager = new PluginManager(m_services, l_plugin_dir, serverPluginSetup(), this);
    m_log_plugins = std::make_shared<LogPluginStarter>(*m_log_service, m_settings->loggingMode());
    m_services->registerService(m_log_plugins);
    m_services->registerService(std::make_shared<LoginPluginStarter>(*m_logins));
    m_services->registerService(std::make_shared<ServerPluginStarter>());
    m_services->registerService(std::shared_ptr<PluginManager>(m_plugin_manager, [](auto *) {}));
    // Applied rules hold functions built by plugin code; the server drops
    // them before the plugin object is deleted.
    connect(m_plugin_manager, &PluginManager::pluginAboutToUnload,
            this, &Server::onPluginAboutToUnload);
    // A plugin loaded at runtime registers commands the owner's extensions
    // may address; re-applying is idempotent.
    connect(m_plugin_manager, &PluginManager::pluginLoaded, this, &Server::onPluginLoaded);

    const QStringList l_plugin_allowlist = readEntries(configPath("plugins.ini"));
    m_plugin_manager->startPlugins(l_plugin_allowlist);
    // After the plugins, so that the files can name what they have.
    onPluginLoaded();
    const auto l_warn = [this] { warnAboutRules(*m_world, *m_rules, *m_actions); };
    l_warn();
    connect(m_world, &World::rulesRead, this, l_warn);
}

void Server::applyCommandExtensions()
{
    m_commands->applyExtensions(configPath("command_extensions.json"), std::bind_front(&PermissionRegistry::isRegistered, m_permissions));
}

void Server::onPluginLoaded()
{
    // The files may have named its commands, permissions and rules before it was there.
    applyCommandExtensions();
    reloadPermissions();
    m_world->connectRules();
}

void Server::reloadPermissions()
{
    m_permission_setup->reload();
    m_lists->checkEverybody();
}

void Server::applyLoggingMode()
{
    m_text_writer->setMode(textLogMode(m_settings->loggingMode()));
    m_log_plugins->setLoggingMode(m_settings->loggingMode());
}

void Server::applyIdAssignment()
{
    m_players.setIdAssignment(m_settings->id_assignment() == "lowest"
                                  ? PlayerDirectory::IdAssignment::Lowest
                                  : PlayerDirectory::IdAssignment::LastFreed);
}

void Server::reloadBackgrounds()
{
    m_background_actions->setNames(readLines(configPath("backgrounds.txt")));
    // A character is known by its place in the list, and every client got the
    // list when it joined, so it cannot change under them.
    if (readLines(configPath("characters.txt")) != m_characters.names()) {
        qCWarning(akashiConfig) << "characters.txt has changed; the new list is used after a restart.";
    }
}

void Server::reloadTexts()
{
    m_texts = TextData::read(*m_config_store);
    m_core_text_filters->loadMedievalWords(configPath("text/autorp.json"));
}

void Server::readMusic()
{
    const auto l_music = config::loadMusicList(configPath("music.json"));
    Floor &l_floor = m_world->defaultFloor();
    l_floor.music_ordered = l_music.ordered;
    l_floor.approved_cdns = m_texts.cdns;
    l_floor.music_songs.clear();
    for (auto it = l_music.songs.constBegin(); it != l_music.songs.constEnd(); ++it) {
        l_floor.music_songs.insert(it.key(), {it.key(), it.value().first, it.value().second});
    }
}

void Server::onConnected(Connection *f_connection)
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
    if (m_players.isFull()) {
        const auto l_waiting = std::find_if(m_sessions.cbegin(), m_sessions.cend(), std::mem_fn(&ClientSession::isWaitingForReconnect));
        if (l_waiting != m_sessions.cend()) {
            removeSession(*l_waiting);
        }
    }

    // Too many players. Reject connection!
    // This also enforces the maximum playercount.
    if (m_players.isFull()) {
        f_connection->send(Ao2Format().write(ao2::DisconnectToClient{.reason = "Maximum playercount has been reached."}.write()));
        connect(f_connection, &Connection::closed, f_connection, &QObject::deleteLater);
        f_connection->close();
        return;
    }

    int user_id = m_players.takeId();
    ClientSession *client = new ClientSession({.identity = {.world = m_world, .characters = &m_characters, .permissions = m_permissions, .authenticators = m_logins, .settings = m_settings}, .packets = m_packets.get()}, f_connection, user_id);

    ClientPerson &l_person = client->person();

    bool is_at_multiclient_limit = false;
    l_person.full_ipid = m_database->fullIpidOf(l_person.address);
    l_person.ipid = shortIpid(l_person.full_ipid);
    const std::optional<BanInfo> l_ban = m_database->bans.activeByIpid(l_person.full_ipid);
    // O(1) same-origin tally from the directory: the new client is not
    // filed yet, so +1 counts its own arrival. This replaces an O(N) scan
    // over every connected client that made a join storm O(N^2).
    int multiclient_count = m_players.sameIpCount(l_person.address) + 1;

    if (multiclient_count > m_settings->multiclient_limit() && !l_person.address.isLoopback())
        is_at_multiclient_limit = true;

    if (l_ban) {
        const QString ban_duration = l_ban->untilText(QStringLiteral("Permanently."));
        const QString l_reason = "Reason: " + l_ban->reason + "\nBan ID: " + QString::number(l_ban->id) + "\nUntil: " + ban_duration;
        l_person.write(ao2::DisconnectToClient{.reason = l_reason}.write());
    }
    if (l_ban || is_at_multiclient_limit) {
        m_players.returnId(user_id);
        // The client is deleted once the connection reports its end, so the
        // rejection message still flushes; the connection bounds the wait.
        connect(f_connection, &Connection::closed, client, &QObject::deleteLater);
        f_connection->close();
        return;
    }

    if (m_network_bans.contains(l_person.address)) {
        l_person.write(ao2::DisconnectToClient{.reason = "Your IP has been banned by a moderator."}.write());
        m_players.returnId(user_id);
        connect(f_connection, &Connection::closed, client, &QObject::deleteLater);
        f_connection->close();
        return;
    }

    m_sessions.append(client);
    m_players.addClient(&l_person);
    m_moderation->applyStoredSanctions(l_person);
    connect(client, &ClientSession::connectionClosed, this, std::bind_front(&Server::onConnectionClosed, this, client));
    connect(&l_person, &ClientPerson::permissionsChanged, m_lists, [this, &l_person] { m_lists->checkPerson(l_person); });
    connect(&l_person, &ClientPerson::identityKnown, this, std::bind_front(&Server::takeOldPlace, this, client));
    connect(client, &ClientSession::reconnectTimedOut, this, std::bind_front(&Server::removeSession, this, client));

    // This is the infamous workaround for
    // tsuserver4. It should disable fantacrypt
    // completely in any client 2.4.3 or newer
    l_person.write(ao2::DecryptorToClient{}.write());
}

void Server::takeOldPlace(ClientSession *f_returning)
{
    const ClientPerson &l_person = f_returning->person();
    const QList<ClientSession *> l_sessions = m_sessions;
    for (ClientSession *l_client : l_sessions) {
        if (l_client != f_returning && l_client->isWaitingForReconnect() &&
            l_client->person().ipid == l_person.ipid && l_client->person().hwid == l_person.hwid) {
            m_movement_actions->takeOver(l_client->identity(), f_returning->identity());
            l_client->cancelReconnectWait();
            removeSession(l_client);
            // Another one may belong to their second client.
            return;
        }
    }
}

void Server::onConnectionClosed(ClientSession *f_client, DisconnectKind f_kind)
{
    // A lost connection may be a network problem the person comes right
    // back from: keep the client and its characters for the grace
    // period. A clean close, a client that never joined, or no grace
    // configured means removal right away.
    const int l_grace_seconds = m_settings->reconnect_grace();
    if (f_kind == DisconnectKind::Lost && l_grace_seconds > 0 && f_client->person().isJoined()) {
        f_client->waitForReconnect(l_grace_seconds);
        return;
    }
    removeSession(f_client);
}

void Server::removeSession(ClientSession *f_client)
{
    if (!m_sessions.removeOne(f_client)) {
        return;
    }
    ClientPerson &l_person = f_client->person();
    const PlayerDisconnectedEvent l_event{.was_joined = l_person.isJoined(), .hwid = l_person.hwid};
    const Actor l_actor = f_client->identity().actor();

    const bool l_was_joined = l_person.isJoined();
    if (l_was_joined) {
        m_moderation->rememberLeft(l_person);
    }
    m_players.removeClient(l_person.sessionId());
    // Somebody who never joined has no place to give up, and nobody hears of
    // them. They may have taken over the areas of a lost connection already.
    if (!l_was_joined) {
        m_movement_actions->giveUpAreas(f_client->identity());
    }
    else {
        for (ClientIdentity *l_identity : std::as_const(l_person.identities)) {
            m_movement_actions->leave(*l_identity);
        }
        for (ClientIdentity *l_identity : std::as_const(l_person.identities)) {
            m_player_list.removeIdentity(l_identity);
        }
    }
    f_client->deleteLater();

    // The player is fully gone; plugins clean up whatever they keyed on them.
    m_events->tell(l_event, l_actor);
}

QString Server::formatAreaOwner(int f_owner_id) const
{
    const ClientIdentity *l_owner = m_players.identityById(f_owner_id);
    if (!l_owner) {
        return {};
    }
    return QStringLiteral("[") + QString::number(l_owner->id()) + QStringLiteral("] ") + l_owner->character();
}

void Server::onAreaUpdate(const Packet &f_packet, int f_floor_id)
{
    const Floor *l_floor = m_world->floorById(f_floor_id);
    if (!l_floor)
        return;
    for (int l_aid : l_floor->area_ids) {
        m_broadcaster->toArea(f_packet, l_aid);
    }
}

void Server::onAreaBuilt(Area *f_area)
{
    connect(f_area->jukebox(), &Jukebox::musicListChanged, this, std::bind_front(&Server::onJukeboxMusicListChanged, this, f_area));
    connect(f_area->jukebox(), &Jukebox::songStarted, this, std::bind_front(&Server::onJukeboxSongStarted, this, f_area));
    m_area_updates->addArea(f_area, f_area->floorId());
    m_lists->watchArea(f_area);
}

void Server::onAreaAboutToBeRemoved(Area *f_area) { m_area_updates->removeArea(f_area); }

void Server::onJukeboxMusicListChanged(Area *f_area)
{
    m_broadcaster->toArea(ao2::SongListToClient{.songs = f_area->jukebox()->resolvedList()}.write(), f_area->id());
}

void Server::onJukeboxSongStarted(Area *f_area, const JukeboxSong &f_song)
{
    const Song l_song{.song = f_song.real_name, .source = music::Source::Jukebox, .title = f_song.name};
    const Outcome l_outcome = m_music_actions->play(Actor::server(QStringLiteral("Jukebox")), f_area->id(), l_song);
    if (!l_outcome.is_done) {
        qCInfo(akashiServer).noquote() << "The jukebox could not play" << f_song.name << "in" << f_area->name() + ":" << l_outcome.text;
    }
}

void Server::onPluginAboutToUnload(const QString &f_plugin_id)
{
    // Looked at when its commands are gone.
    m_lists->checkEverybody();

    int l_removed = 0;
    for (Floor &l_floor : m_world->floors()) {
        l_removed += m_rules->detach(f_plugin_id, l_floor.rules);
    }
    const QVector<Area *> l_areas = m_world->areas();
    for (Area *l_area : l_areas) {
        l_removed += m_rules->detach(f_plugin_id, l_area->rules());
        l_area->jukebox()->dropPolicyOf(f_plugin_id);
    }
    if (l_removed > 0) {
        qCInfo(akashiPlugins) << "Stopped" << l_removed << "area rule(s) of plugin" << f_plugin_id;
    }
}

void Server::shutdown()
{
    if (m_stage == Stage::Stopped) {
        return;
    }
    setStage(Stage::Draining);
    const QList<ClientSession *> l_connected = m_sessions;
    for (ClientSession *l_client : l_connected) {
        if (l_client->person().isJoined()) {
            l_client->identity().sendServerMessage(QStringLiteral("The server is shutting down."));
        }
    }
    if (m_plugin_manager) {
        m_plugin_manager->shutdownAll();
    }
    for (ClientSession *l_client : l_connected) {
        l_client->person().closeConnection();
    }

    // Empty the roster first so no teardown broadcast writes to a neighbour
    // mid-destruction, then delete synchronously - a deleteLater posted here
    // never runs, because the event loop is already gone at this point.
    const QList<ClientSession *> l_clients = std::exchange(m_sessions, {});
    m_players.clear();
    // Drop the observer's player pointers too: deleting the sessions below
    // destroys their ClientIdentity children, and the observer would otherwise be
    // left holding dangling references for the rest of its life.
    m_player_list.clear();
    qDeleteAll(l_clients);

    delete m_listener;
    m_listener = nullptr;
    // The registry holds the core systems, which read the settings and the
    // database; it goes before both.
    delete m_logins;
    delete m_roles;
    delete m_database;
    delete m_auth_throttle;
    delete m_commands;
    delete m_permissions;
    delete m_actions;
    delete m_rules;
    delete m_text_filters;
    delete m_settings;
    setStage(Stage::Stopped);
}

} // namespace akashi
