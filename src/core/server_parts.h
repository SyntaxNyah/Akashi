#pragma once

#include <memory>

class PlayerList;
class ServerSettings;

namespace akashi {

class AclRolesHandler;
class Actions;
class AreaActions;
class AreaRules;
class BackgroundActions;
class EvidenceActions;
class NotecardActions;
class TestimonyActions;
class TimerActions;
struct TextData;
class ArupBroadcaster;
class AuthThrottle;
class AuthenticatorRegistry;
class Broadcaster;
class CharacterActions;
class CharacterList;
class CommandListSender;
class CommandRegistry;
class CommandService;
class ConfigStore;
class CoreModerationService;
class JudgeActions;
class LogService;
class MusicActions;
class IcChatActions;
class OocChatActions;
class MovementActions;
class PacketService;
class PermissionRegistry;
class PermissionSetup;
class PlayerDirectory;
class RuleRegistry;
class ServerDatabase;
class ServiceRegistry;
class TextFilterRegistry;
class TextLogWriter;
class World;
class WorldEditor;

// The parts of the server one connection works with. Server owns them
// all; a test fills in only what it needs.
struct ServerParts
{
    World *world = nullptr;
    PlayerDirectory *players = nullptr;
    Broadcaster *broadcaster = nullptr;
    CharacterList *characters = nullptr;
    ConfigStore *config = nullptr;
    ServerSettings *settings = nullptr;
    const TextData *texts = nullptr;

    Actions *actions = nullptr;
    AreaActions *area_actions = nullptr;
    BackgroundActions *background_actions = nullptr;
    NotecardActions *notecard_actions = nullptr;
    TestimonyActions *testimony_actions = nullptr;
    TimerActions *timer_actions = nullptr;
    MusicActions *music_actions = nullptr;
    IcChatActions *ic_chat_actions = nullptr;
    OocChatActions *ooc_chat_actions = nullptr;
    EvidenceActions *evidence_actions = nullptr;
    JudgeActions *judge_actions = nullptr;
    MovementActions *movement_actions = nullptr;
    CharacterActions *character_actions = nullptr;
    RuleRegistry *rules = nullptr;
    AreaRules *area_rules = nullptr;
    TextFilterRegistry *text_filters = nullptr;
    PermissionRegistry *permissions = nullptr;
    AclRolesHandler *roles = nullptr;
    const CommandRegistry *commands = nullptr;
    // Runs what somebody typed.
    const CommandService *command_service = nullptr;
    CommandListSender *command_lists = nullptr;
    CoreModerationService *moderation = nullptr;
    ServerDatabase *database = nullptr;

    AuthenticatorRegistry *authenticators = nullptr;
    AuthThrottle *auth_throttle = nullptr;

    LogService *log = nullptr;
    TextLogWriter *text_log = nullptr;

    ArupBroadcaster *area_updates = nullptr;
    PlayerList *player_list = nullptr;

    WorldEditor *world_editor = nullptr;
    PermissionSetup *permission_setup = nullptr;

    std::shared_ptr<PacketService> packets;
    ServiceRegistry *services = nullptr;
};

} // namespace akashi
