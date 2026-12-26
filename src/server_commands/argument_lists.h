// AI-generated: written by Claude.
#pragma once

namespace akashi {
class AccountStore;
class AclRolesHandler;
class Actions;
class BackgroundActions;
class CommandRegistry;
class ConfigStore;
class PairGroups;
class RuleRegistry;
class ServiceRegistry;
struct TextData;
class World;
}

namespace akashi::commands {

// Where the values of the lists come from that only the server knows.
struct ArgumentListSources
{
    const AclRolesHandler &roles;
    const AccountStore &accounts;
    const Actions &actions;
    const BackgroundActions &backgrounds;
    const ConfigStore &config;
    const PairGroups &pair_groups;
    const RuleRegistry &rules;
    const ServiceRegistry &services;
    const TextData &texts;
    World &world;
};

// The lists for Argument::from(): account, action, area, background, dice,
// floor, floor_file, pair_layout, plugin, position, role, rule, sanction, status and
// testimony. The sources have to live as long as the commands are used.
//
// Clients know these themselves: character, command, person, song, and
// setting_page, setting and setting_value from STL.
void registerArgumentLists(CommandRegistry &f_registry, const ArgumentListSources &f_sources);

} // namespace akashi::commands
