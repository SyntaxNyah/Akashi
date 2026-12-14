#pragma once

#include "akashi_core_export.h"

class ServerSettings;

namespace akashi {

class ArupBroadcaster;
class Broadcaster;
class CharacterList;
class PlayerDirectory;
class RuleRegistry;
class TextFilterRegistry;
class World;

// What the rule actions of the server work with.
struct RuleActionParts
{
    const PlayerDirectory *players = nullptr;
    const World *world = nullptr;
    const CharacterList *characters = nullptr;
    const TextFilterRegistry *text_filters = nullptr;
    const Broadcaster *broadcaster = nullptr;
    ArupBroadcaster *area_updates = nullptr;
    const ServerSettings *settings = nullptr;
};

// Registers the rule actions that ship with the core server. Before-actions
// check events; after-actions populate the client or react to the world.
AKASHI_CORE_EXPORT void registerCoreRuleActions(const RuleActionParts &f_parts, RuleRegistry &f_registry);

} // namespace akashi
