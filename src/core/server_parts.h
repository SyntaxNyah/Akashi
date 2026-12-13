#pragma once

#include <memory>

class DbManager;
class PlayerStateObserver;
class QTimer;
class ServerSettings;

namespace akashi {

class AreaEvidence;
class ArupBroadcaster;
class AuthThrottle;
class AuthenticatorRegistry;
class Broadcaster;
class CharacterList;
class CommandService;
class CoreModerationService;
class Floodguard;
class JudgeControls;
class LogService;
class Music;
class IcChat;
class OocChat;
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

    Music *music = nullptr;
    IcChat *ic_chat = nullptr;
    OocChat *ooc_chat = nullptr;
    AreaEvidence *evidence = nullptr;
    JudgeControls *judge = nullptr;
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
    PlayerStateObserver *player_updates = nullptr;
    Floodguard *floodguard = nullptr; // for messages in the whole server
    QTimer *timer = nullptr;          // the one that counts for every area

    std::shared_ptr<PacketService> packets;
    ServiceRegistry *services = nullptr;
};

} // namespace akashi
