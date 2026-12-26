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
#pragma once

#include "akashi_core_export.h"
#include "core/character_list.h"
#include "core/exit_code.h"
#include "core/network_bans.h"
#include "core/player_directory.h"
#include "core/player_list.h"
#include "core/text_data.h"
#include "world/floodguard.h"

#include <QList>
#include <QObject>
#include <QString>

#include <memory>

class ServerPublisher;
class ServerSettings;

namespace akashi {

class AclRolesHandler;
class Actions;
class Area;
class AreaActions;
class AreaOverview;
class ArupBroadcaster;
class AuthThrottle;
class AuthenticatorRegistry;
class BackgroundActions;
class Broadcaster;
class CharacterActions;
class ClientLogin;
class ClientSession;
class CommandService;
class ConfigStore;
class Connection;
class ConsoleMenu;
class CoreModerationService;
class CoreTextFilters;
class DatabaseService;
class DatabaseTasks;
class Events;
class EvidenceActions;
class IcChatActions;
class PairGroups;
class JudgeActions;
struct JukeboxSong;
class ListSender;
class Listener;
class LogPluginStarter;
class LogService;
class LoginSetup;
class MovementActions;
class MusicActions;
class NotecardActions;
class OocChatActions;
class PacketService;
class PermissionRegistry;
class PermissionSetup;
class PluginManager;
class RuleRegistry;
class Scheduler;
class ServerDatabase;
class ServiceRegistry;
class SettingPages;
class TestimonyActions;
class TextFilterRegistry;
class TextLogWriter;
class TimerActions;
class World;
class WorldEditor;
enum class DisconnectKind;

// The server: creates all of its parts and connects them, starts, lets people
// in and out, and stops. What it can do is in the parts. Nothing else knows
// this class, so a part gets what it needs when it is made.
class AKASHI_CORE_EXPORT Server : public QObject
{
    Q_OBJECT

  public:
    enum class Stage
    {
        Configuring,
        ServicesConstructed,
        ContentLoaded,
        PluginsLoaded,
        Listening,
        Running,
        Draining,
        Stopped,
    };
    Q_ENUM(Stage)

    explicit Server(QObject *parent = nullptr);

    // Runs shutdown() as a safety net; normally it is called explicitly.
    ~Server();

    // Builds and starts the server. Returns the exit code describing why
    // startup failed.
    ExitCode start();

    // Stops the server. Safe to call more than once.
    void shutdown();

    Stage stage() const { return m_stage; }

    // Only complete after start().
    ServiceRegistry *services() const { return m_services; }
    const ServerSettings &settings() const { return *m_settings; }
    const PermissionSetup &permissionSetup() const { return *m_permission_setup; }
    ConsoleMenu *console() const { return m_console_menu; }

  Q_SIGNALS:
    void stageChanged(Server::Stage f_stage);

  private:
    void setStage(Stage f_stage);
    QString configPath(const QString &f_file) const;

    // --- Starting ---

    // The parts, once it is certain that the configuration is right.
    void buildCore();
    void createActions();
    void loadContent();
    void connectReload();
    void registerCommands();
    void registerPackets();
    // Opens the port. Not with --check-config.
    ExitCode listen();
    void startPlugins();
    void applyCommandExtensions();

    // --- Reading files again ---

    void applyLoggingMode();
    void applyIdAssignment();
    void reloadPermissions();
    void reloadBackgrounds();
    void reloadTexts();
    void readMusic();

    // --- People ---

    void onConnected(Connection *f_connection);
    void onConnectionClosed(ClientSession *f_client, DisconnectKind f_kind);
    // For somebody who comes back, seen by the address and the hardware id,
    // while their lost connection still waits for them. They are in the same
    // area again and still CM, but have to log in again.
    void takeOldPlace(ClientSession *f_returning);
    // Out of the player list and their areas. The object goes a little later.
    void removeSession(ClientSession *f_client);

    // --- Areas ---

    void onAreaBuilt(Area *f_area);
    void onAreaAboutToBeRemoved(Area *f_area);
    void onJukeboxMusicListChanged(Area *f_area);
    void onJukeboxSongStarted(Area *f_area, const JukeboxSong &f_song);
    void onAreaUpdate(const Packet &f_packet, int f_floor_id);
    // "[id] character", which is how clients show a CM.
    QString formatAreaOwner(int f_owner_id) const;

    // Takes the rules of a plugin out of every floor and area. They hold
    // functions of the plugin, so this has to happen before it is gone.
    void onPluginAboutToUnload(const QString &f_plugin_id);
    void onPluginLoaded();

    Stage m_stage = Stage::Configuring;
    int m_port = 0;

    // Those without an owner here belong to the QObject tree or are deleted in
    // shutdown(), where the order matters.
    Listener *m_listener = nullptr;
    ServerPublisher *m_publisher = nullptr;
    ConfigStore *m_config_store = nullptr;
    ServerSettings *m_settings = nullptr;
    ServiceRegistry *m_services = nullptr;
    DatabaseService *m_database_service = nullptr;
    ServerDatabase *m_database = nullptr;
    LogService *m_log_service = nullptr;
    std::shared_ptr<TextLogWriter> m_text_writer;
    std::shared_ptr<LogPluginStarter> m_log_plugins;
    Scheduler *m_scheduler = nullptr;
    PluginManager *m_plugin_manager = nullptr;
    ConsoleMenu *m_console_menu = nullptr;

    World *m_world = nullptr;
    RuleRegistry *m_rules = nullptr;
    AclRolesHandler *m_roles = nullptr;
    PermissionRegistry *m_permissions = nullptr;
    AuthenticatorRegistry *m_logins = nullptr;
    AuthThrottle *m_auth_throttle = nullptr;
    TextFilterRegistry *m_text_filters = nullptr;
    CommandService *m_commands = nullptr;
    ListSender *m_lists = nullptr;
    std::unique_ptr<SettingPages> m_setting_pages;
    ArupBroadcaster *m_area_updates = nullptr;
    std::shared_ptr<Events> m_events;
    std::unique_ptr<AreaOverview> m_area_overview;
    Actions *m_actions = nullptr;

    CharacterList m_characters;
    TextData m_texts;
    NetworkBans m_network_bans;
    // The IC rate limit of the whole server; areas each have their own.
    Floodguard m_message_floodguard;
    PlayerDirectory m_players;
    // The oldest first.
    QList<ClientSession *> m_sessions;
    PlayerList m_player_list;

    std::shared_ptr<PacketService> m_packets;
    // The classes with the commands and the packets. The registries call them,
    // so they have to stay.
    QList<std::shared_ptr<void>> m_core_handlers;

    std::unique_ptr<ClientLogin> m_login;
    std::unique_ptr<LoginSetup> m_login_setup;
    std::unique_ptr<PermissionSetup> m_permission_setup;
    std::unique_ptr<WorldEditor> m_world_editor;
    std::unique_ptr<DatabaseTasks> m_database_tasks;
    std::unique_ptr<CoreTextFilters> m_core_text_filters;
    std::unique_ptr<Broadcaster> m_broadcaster;
    std::shared_ptr<CoreModerationService> m_moderation;

    std::unique_ptr<MusicActions> m_music_actions;
    std::unique_ptr<BackgroundActions> m_background_actions;
    std::unique_ptr<PairGroups> m_pair_groups;
    std::unique_ptr<IcChatActions> m_ic_chat_actions;
    std::unique_ptr<OocChatActions> m_ooc_chat_actions;
    std::unique_ptr<EvidenceActions> m_evidence_actions;
    std::unique_ptr<AreaActions> m_area_actions;
    std::unique_ptr<NotecardActions> m_notecard_actions;
    std::unique_ptr<TestimonyActions> m_testimony_actions;
    std::unique_ptr<TimerActions> m_timer_actions;
    std::unique_ptr<JudgeActions> m_judge_actions;
    std::unique_ptr<MovementActions> m_movement_actions;
    std::unique_ptr<CharacterActions> m_character_actions;
};

} // namespace akashi
