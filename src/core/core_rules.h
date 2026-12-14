#pragma once

#include "akashi/action.h"
#include "akashi_core_export.h"

class ServerSettings;

namespace akashi {

class Actions;
class Broadcaster;
class CharacterList;
class PlayerDirectory;
class RuleRegistry;
class TextFilterRegistry;
class World;

// What the rules of the server work with.
struct CoreRuleParts
{
    const PlayerDirectory *players = nullptr;
    const World *world = nullptr;
    const CharacterList *characters = nullptr;
    const TextFilterRegistry *text_filters = nullptr;
    const Broadcaster *broadcaster = nullptr;
    const ServerSettings *settings = nullptr;
};

// Adds the rules that come with the server.
AKASHI_CORE_EXPORT void addCoreRules(const CoreRuleParts &f_parts, RuleRegistry &f_rules);

// Why a rule would never do anything for an action or event, if it would not.
AKASHI_CORE_EXPORT Refusal ruleProblem(const RuleRegistry &f_rules, const Actions &f_actions, const QString &f_action, const QString &f_rule);
// Puts those of the attached rules that do nothing into the server log.
AKASHI_CORE_EXPORT void warnAboutRules(World &f_world, const RuleRegistry &f_rules, const Actions &f_actions);

} // namespace akashi
