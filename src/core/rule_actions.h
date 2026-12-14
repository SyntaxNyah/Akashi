#pragma once

#include "akashi_core_export.h"

namespace akashi {

class RuleRegistry;
struct ServerParts;

// Registers the rule actions that ship with the core server. Before-actions
// check events; after-actions populate the client or react to the world.
AKASHI_CORE_EXPORT void registerCoreRuleActions(const ServerParts &f_parts, RuleRegistry &f_registry);

} // namespace akashi
