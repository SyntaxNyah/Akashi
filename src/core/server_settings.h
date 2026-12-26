#pragma once

#include "akashi/permissions.h"
#include "akashi_core_export.h"
#include "core/client_versions.h"
#include "settings/settings.h"

#include <QTime>
#include <QUrl>

// The two ways a moderator can log in: one shared modpass, or per-user
// accounts in the database. The typed view of the auth setting below.
enum class AuthType
{
    SIMPLE,
    ADVANCED
};

// The settings of config.json. Every setting is declared exactly once, here.
class AKASHI_CORE_EXPORT ServerSettings : public akashi::Settings
{
  public:
    // What is neither of these takes super. They are functions, because the
    // permission may not be there yet when a static value is made.
    static akashi::SettingOptions everyday(const QString &f_title, const QString &f_group, akashi::SettingKind f_kind = akashi::SettingKind::FromValue) { return {.permission = akashi::permission::settings_server, .title = f_title, .group = f_group, .kind = f_kind}; }
    static akashi::SettingOptions afterRestart(const QString &f_title, const QString &f_group) { return {.needs_restart = true, .title = f_title, .group = f_group}; }
    // A wrong value here locks everybody out, or keeps the server from
    // starting.
    static akashi::SettingOptions onlyInFile(const QString &f_title, const QString &f_group, akashi::SettingKind f_kind = akashi::SettingKind::FromValue) { return {.only_in_file = true, .title = f_title, .group = f_group, .kind = f_kind}; }

    explicit ServerSettings(akashi::ConfigStore *f_store) :
        Settings(f_store, "config") {}

    // The name the server talks under.
    QString nickname() const { return server_nickname().isEmpty() ? server_name() : server_nickname(); }
    QUrl assetUrl() const { return QUrl(asset_url()); }
    AuthType authType() const { return auth().compare(QLatin1String("advanced"), Qt::CaseInsensitive) == 0 ? AuthType::ADVANCED : AuthType::SIMPLE; }
    QString loggingMode() const { return logging().toLower(); }

    akashi::Setting<QString> bind_ip{this, "Options/bind_ip", "all", "The IP address to listen on, or all for every address.", {}, onlyInFile("Address to listen on", "Network")};
    akashi::Setting<int> port{this, "Options/port", 27016, "The port to listen for incoming connections on.", akashi::inRange(1, 65535), onlyInFile("Port", "Network")};
    akashi::Setting<int> secure_port{this, "Options/secure_port", -1, "The port to advertise for SSL, or -1 for none.", akashi::inRange(-1, 65535), {.title = "Port for SSL", .group = "Network"}};
    akashi::Setting<int> ms_port{this, "Options/ms_port", 27016, "Unused legacy master server port.", akashi::inRange(1, 65535), onlyInFile("Old master server port", "Network")};
    akashi::Setting<int> webao_port{this, "Options/webao_port", 27017, "The port advertised to WebAO users.", akashi::inRange(1, 65535), onlyInFile("Port for WebAO", "Network")};
    akashi::Setting<int> max_players{this, "Options/max_players", 100, "The maximum number of players that can join at once.", akashi::atLeast(1), afterRestart("Most players", "Players")};
    akashi::Setting<QString> server_name{this, "Options/server_name", "An Unnamed Server", "The server name shown on the master server.", {}, everyday("Server name", "General")};
    akashi::Setting<QString> server_nickname{this, "Options/server_nickname", "", "The name used in messages sent by the server. Falls back to the server name.", {}, everyday("Server nickname", "General")};
    akashi::Setting<QString> server_description{this, "Options/server_description", "This is a placeholder server description. Tell the world of AO who you are here!", "The server description shown on the master server.", {}, everyday("Server description", "General", akashi::SettingKind::LongText)};
    akashi::Setting<QString> motd{this, "Options/motd", "MOTD is not set.", "The message of the day sent to joining users.", {}, {.permission = akashi::permission::motd, .title = "Message of the day", .group = "General", .kind = akashi::SettingKind::LongText}};
    akashi::Setting<QVariantList> client_versions{this, "Options/client_versions", {}, "Which clients may join. An empty list accepts every client, otherwise only those in it may join. Each entry has client, the name of the client like AO2 or webAO, and can have minimum, the oldest version that may join, in quotes. message is what the player reads when they are refused, and {software}, {version}, {minimum} and {clients}, the ones that may join, are filled in. allowed set to false refuses a client too, but with its own message. An entry for the client * holds the message for all clients without an entry; with allowed set to true it lets them join instead.", {.fits = akashi::areClientVersions}, onlyInFile("Allowed clients", "Players")};
    akashi::Setting<QString> auth{this, "Options/auth", "simple", "The authentication system: simple (one shared modpass), advanced (user accounts), or the id of a plugin-provided system. Chosen at launch; changes take effect on restart.", {}, onlyInFile("Authentication", "Login")};
    akashi::Setting<QString> modpass{this, "Options/modpass", "changeme", "The moderator password used with simple authorization.", {}, {.is_secret = true, .only_in_file = true, .title = "Moderator password", .group = "Login"}};
    akashi::Setting<int> logbuffer{this, "Options/logbuffer", 500, "The number of log messages an area stores.", akashi::atLeast(0), afterRestart("Messages kept per area", "Logging")};
    akashi::Setting<QString> logging{this, "Options/logging", "modcall", "The logging type: modcall, full and fullarea write text logs; sql keeps modcall text logs and captures everything in the sql-logger plugin's database.", akashi::oneOf({"modcall", "full", "fullarea", "sql"}), {.title = "What is logged", .group = "Logging"}};
    akashi::Setting<int> maximum_statements{this, "Options/maximum_statements", 10, "The maximum number of statements the testimony recorder stores.", akashi::atLeast(0), everyday("Longest testimony", "Chat")};
    akashi::Setting<int> multiclient_limit{this, "Options/multiclient_limit", 15, "The maximum number of connections from the same IP address.", akashi::atLeast(1), {.title = "Most connections per address", .group = "Players"}};
    akashi::Setting<int> reconnect_grace{this, "Options/reconnect_grace", 0, "How many seconds a client that lost its connection keeps its place for a reconnect. 0 removes it immediately; while a client waits, its character stays taken.", akashi::atLeast(0), {.title = "Time to reconnect", .group = "Players"}};
    akashi::Setting<QString> id_assignment{this, "Options/id_assignment", "last_freed", "How player IDs are handed out: last_freed gives a new arrival the most recently freed ID, lowest always the lowest free one.", akashi::oneOf({"last_freed", "lowest"}), {.title = "Player IDs", .group = "Players"}};
    akashi::Setting<int> maximum_characters{this, "Options/maximum_characters", 256, "The maximum length of chat messages and commands.", akashi::atLeast(50), everyday("Longest message", "Chat")};
    akashi::Setting<int> message_floodguard{this, "Options/message_floodguard", 250, "The minimum time between messages in an area, in milliseconds.", akashi::inRange(0, 60000), everyday("Pause between messages, area", "Chat")};
    akashi::Setting<int> global_message_floodguard{this, "Options/global_message_floodguard", 0, "The minimum time between messages in the whole server, in milliseconds.", akashi::inRange(0, 60000), everyday("Pause between messages, server", "Chat")};
    akashi::Setting<bool> pair_groups{this, "Options/pair_groups", true, "Whether players can invite each other to pair groups. Ordinary pairs always work.", {}, everyday("Pair groups", "Pair groups")};
    akashi::Setting<bool> pair_follow{this, "Options/pair_follow", true, "Whether a pair group can keep the one who speaks in the middle.", {}, everyday("Follow the speaker", "Pair groups")};
    akashi::Setting<bool> pair_wide{this, "Options/pair_wide", true, "Whether a pair group can stand at several places of the courtroom, with the picture moving between them.", {}, everyday("Wide court", "Pair groups")};
    akashi::Setting<bool> pair_commentary{this, "Options/pair_commentary", false, "Whether the players of a pair group can comment from the corner while one of them speaks.", {}, everyday("Commentary", "Pair groups")};
    akashi::Setting<int> pair_group_size{this, "Options/pair_group_size", 8, "The maximum number of players in a pair group.", akashi::inRange(2, 20), everyday("Largest group", "Pair groups")};
    akashi::Setting<int> pair_invitation_time{this, "Options/pair_invitation_time", 60, "How many seconds a player has to answer an invitation to a pair group.", akashi::inRange(1, 600), everyday("Time to answer", "Pair groups")};
    akashi::Setting<int> pair_comment_length{this, "Options/pair_comment_length", 120, "The maximum length of a comment from the corner.", akashi::atLeast(10), everyday("Longest comment", "Pair groups")};
    akashi::Setting<int> packet_rate_limit_soft{this, "Options/packet_rate_limit_soft", 10, "Sending packets faster than this warns the client.", {}, onlyInFile("Packet limit, warning", "Network")};
    akashi::Setting<int> packet_rate_limit_hard{this, "Options/packet_rate_limit_hard", 20, "Sending packets faster than this disconnects the client.", {}, onlyInFile("Packet limit, disconnect", "Network")};
    akashi::Setting<int> afk_timeout{this, "Options/afk_timeout", 300, "Seconds without input before a player counts as AFK.", akashi::inRange(1, 86400), everyday("Away after", "Players")};
    akashi::Setting<QString> console_socket{this, "Options/console_socket", "akashi-console", "The local socket the akashi-console attach client connects to; a named pipe on Windows. On Linux a name containing a slash is used as a full path. Servers sharing a machine need distinct names. Empty turns attaching off.", {}, onlyInFile("Console socket", "Network")};
    akashi::Setting<QString> asset_url{this, "Options/asset_url", "", "The URL of the server's asset repository, used by WebAO users.", akashi::emptyOr(akashi::url()), {.title = "Asset URL", .group = "General", .kind = akashi::SettingKind::Url}};
    akashi::Setting<QString> trusted_proxies{this, "Options/trusted_proxies", "", "Comma-separated IPs or CIDR subnets of reverse proxies that are trusted to tell the real client IP. localhost is always trusted; empty trusts only localhost.", {}, onlyInFile("Trusted proxies", "Network", akashi::SettingKind::List)};
    akashi::Setting<QString> proxy_header{this, "Options/proxy_header", "", "The header in which your reverse proxy writes the real client IP, like x-forwarded-for or x-real-ip. Only this one is believed, so clients cannot make up an address with another. Empty takes x-forwarded-for, or x-real-ip if there is none.", {}, onlyInFile("Proxy header", "Network")};
    akashi::Setting<bool> advertise{this, "Advertiser/advertise", true, "Whether the server appears on the master server.", {}, {.title = "Show in the server list", .group = "Server list"}};
    akashi::Setting<QString> ms_ip{this, "Advertiser/ms_ip", "https://servers.aceattorneyonline.com/servers", "The address of the master server.", akashi::url(), {.title = "Master server", .group = "Server list", .kind = akashi::SettingKind::Url}};
    akashi::Setting<QString> hostname{this, "Advertiser/hostname", "", "Optional hostname of the server, disables automatic IP detection.", {}, {.title = "Host name", .group = "Server list"}};
    akashi::Setting<bool> cloudflare_enabled{this, "Advertiser/cloudflare_enabled", false, "Whether the advertised WebAO port is rewritten to 80 for Cloudflare tunnels.", {}, {.title = "Cloudflare", .group = "Server list"}};
    akashi::Setting<int> max_value{this, "Dice/max_value", 100, "The maximum number of sides dice can have.", akashi::atLeast(1), everyday("Most sides", "Dice")};
    akashi::Setting<int> max_dice{this, "Dice/max_dice", 100, "The maximum number of dice rolled at once.", akashi::atLeast(1), everyday("Most dice", "Dice")};
    akashi::Setting<int> max_login_attempts{this, "Options/max_login_attempts", 5, "The maximum number of failed login attempts before lockout.", akashi::inRange(1, 100), {.title = "Login attempts", .group = "Login"}};
    akashi::Setting<int> login_lockout_seconds{this, "Options/login_lockout_seconds", 60, "How long a lockout lasts after too many failed login attempts, in seconds.", akashi::inRange(5, 3600), {.title = "Lockout", .group = "Login"}};
    akashi::Setting<bool> password_requirements{this, "Password/password_requirements", true, "Whether password requirements are enforced under advanced authorization.", {}, {.title = "Check new passwords", .group = "Passwords"}};
    akashi::Setting<int> pass_min_length{this, "Password/pass_min_length", 8, "The minimum password length.", akashi::atLeast(0), {.title = "Shortest password", .group = "Passwords"}};
    akashi::Setting<int> pass_max_length{this, "Password/pass_max_length", 0, "The maximum password length, or 0 for unlimited.", akashi::atLeast(0), {.title = "Longest password", .group = "Passwords"}};
    akashi::Setting<bool> pass_required_mix_case{this, "Password/pass_required_mix_case", true, "Whether passwords need both upper and lower case letters.", {}, {.title = "Upper and lower case", .group = "Passwords"}};
    akashi::Setting<bool> pass_required_numbers{this, "Password/pass_required_numbers", true, "Whether passwords need at least one number.", {}, {.title = "Number", .group = "Passwords"}};
    akashi::Setting<bool> pass_required_special{this, "Password/pass_required_special", true, "Whether passwords need at least one special character.", {}, {.title = "Special character", .group = "Passwords"}};
    akashi::Setting<bool> pass_can_contain_username{this, "Password/pass_can_contain_username", false, "Whether passwords may contain the username.", {}, {.title = "May contain the user name", .group = "Passwords"}};
    akashi::Setting<QTime> maintenance_time{this, "Database/maintenance_time", QTime(), "The time of day when database maintenance runs, for example 04:30. Empty to disable.", akashi::emptyOrTime(), afterRestart("Maintenance at", "Database")};
    akashi::Setting<QString> maintenance_day{this, "Database/maintenance_day", "daily", "How often maintenance runs: daily, or a weekday like sunday for once a week.", akashi::oneOf({"daily", "monday", "tuesday", "wednesday", "thursday", "friday", "saturday", "sunday"}), afterRestart("Day of maintenance", "Database")};
    akashi::Setting<bool> maintenance_vacuum{this, "Database/maintenance_vacuum", false, "Whether maintenance also compacts the databases with VACUUM.", {}, {.title = "Compact the databases", .group = "Database"}};
    akashi::Setting<int> maintenance_max_players{this, "Database/maintenance_max_players", -1, "Maintenance waits while more players than this are online, or -1 to run regardless.", akashi::atLeast(-1), afterRestart("Most players during maintenance", "Database")};
    akashi::Setting<QTime> backup_time{this, "Database/backup_time", QTime(), "The time of day when database backups run, for example 05:00. Empty to disable.", akashi::emptyOrTime(), afterRestart("Backups at", "Database")};
    akashi::Setting<QString> backup_day{this, "Database/backup_day", "daily", "How often backups run: daily, or a weekday like sunday for once a week.", akashi::oneOf({"daily", "monday", "tuesday", "wednesday", "thursday", "friday", "saturday", "sunday"}), afterRestart("Day of backups", "Database")};
    akashi::Setting<int> backup_keep{this, "Database/backup_keep", 7, "How many backups of each database to keep.", akashi::atLeast(1), {.title = "Backups kept", .group = "Database"}};
};
