#pragma once

#include <memory>

class DbManager;
class PlayerList;
class QTimer;
class ServerSettings;

namespace akashi {

class EvidenceActions;
class ArupBroadcaster;
class AuthThrottle;
class AuthenticatorRegistry;
class Broadcaster;
class CharacterActions;
class CharacterList;
class CommandService;
class CoreModerationService;
class JudgeActions;
class LogService;
class MusicActions;
class IcChatActions;
class OocChatActions;
class MovementActions;
class PacketService;
class PermissionRegistry;
class PlayerDirectory;
class RuleRegistry;
class ServiceRegistry;
class TextFilterRegistry;
class TextLogWriter;
class World;

// The parts of the server one connection works with. ServerContext owns them
// all; a test fills in only what it needs.
struct ServerParts
{
    World *world = nullptr;
    PlayerDirectory *players = nullptr;
    Broadcaster *broadcaster = nullptr;
    CharacterList *characters = nullptr;
    ServerSettings *settings = nullptr;

    MusicActions *music_actions = nullptr;
    IcChatActions *ic_chat_actions = nullptr;
    OocChatActions *ooc_chat_actions = nullptr;
    EvidenceActions *evidence_actions = nullptr;
    JudgeActions *judge_actions = nullptr;
    MovementActions *movement_actions = nullptr;
    CharacterActions *character_actions = nullptr;
    RuleRegistry *rules = nullptr;
    TextFilterRegistry *text_filters = nullptr;
    PermissionRegistry *permissions = nullptr;
    CommandService *commands = nullptr;
    CoreModerationService *moderation = nullptr;
    DbManager *database = nullptr;

    AuthenticatorRegistry *authenticators = nullptr;
    AuthThrottle *auth_throttle = nullptr;

    LogService *log = nullptr;
    TextLogWriter *text_log = nullptr;

    ArupBroadcaster *area_updates = nullptr;
    PlayerList *player_list = nullptr;
    QTimer *timer = nullptr; // the one that counts for every area

    std::shared_ptr<PacketService> packets;
    ServiceRegistry *services = nullptr;
};

} // namespace akashi
