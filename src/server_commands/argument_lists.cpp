// AI-generated: written by Claude.
#include "server_commands/argument_lists.h"

#include "commands/command_registry.h"
#include "core/account_store.h"
#include "core/actions.h"
#include "core/actions/background_actions.h"
#include "core/events.h"
#include "core/pair_groups.h"
#include "core/permission_registry.h"
#include "core/text_data.h"
#include "plugins/plugin_manager.h"
#include "plugins/service_registry.h"
#include "settings/config_store.h"
#include "world/area.h"
#include "world/floor.h"
#include "world/rule_registry.h"
#include "world/world.h"

#include <QDir>

#include <algorithm>

namespace akashi::commands {

static QList<ArgumentValue> plain(QStringList f_values)
{
    f_values.sort();
    QList<ArgumentValue> l_values;
    for (const QString &l_value : std::as_const(f_values)) {
        l_values.append({l_value});
    }
    return l_values;
}

// The files in a folder, without their ending.
static QList<ArgumentValue> files(const QString &f_folder, const QString &f_ending)
{
    QStringList l_names = QDir(f_folder).entryList({"*" + f_ending}, QDir::Files);
    for (QString &l_name : l_names) {
        l_name.chop(f_ending.size());
    }
    return plain(l_names);
}

static QList<ArgumentValue> areas(const World &f_world)
{
    QList<ArgumentValue> l_values;
    for (const Area *l_area : f_world.areas()) {
        const Floor *l_floor = f_world.floorCount() > 1 ? f_world.floorById(f_world.floorIdForArea(l_area->id())) : nullptr;
        l_values.append({QString::number(l_area->id()), l_floor ? l_area->name() + ", " + l_floor->name : l_area->name()});
    }
    return l_values;
}

static QList<ArgumentValue> floors(World &f_world)
{
    QList<ArgumentValue> l_values;
    for (const Floor &l_floor : std::as_const(f_world.floors())) {
        l_values.append({QString::number(l_floor.id), l_floor.name});
    }
    return l_values;
}

static QList<ArgumentValue> plugins(const ServiceRegistry &f_services)
{
    QList<ArgumentValue> l_values;
    if (const auto l_manager = f_services.resolve<PluginManager>(QStringLiteral("akashi.plugins"))) {
        const QList<PluginInfo> l_plugins = l_manager->plugins();
        for (const PluginInfo &l_plugin : l_plugins) {
            l_values.append({l_plugin.id, l_plugin.state == PluginInfo::State::Started ? QStringLiteral("running") : QStringLiteral("not running")});
        }
    }
    return l_values;
}

void registerArgumentLists(CommandRegistry &f_registry, const ArgumentListSources &f_sources)
{
    const QString l_owner = QStringLiteral("core");
    f_registry.addArgumentList("account", [&accounts = f_sources.accounts] { return plain(accounts.names()); }, l_owner);
    f_registry.addArgumentList("action", [&actions = f_sources.actions] { return plain(actions.names() + Events::names()); }, l_owner);
    f_registry.addArgumentList("area", [&world = f_sources.world] { return areas(world); }, l_owner);
    f_registry.addArgumentList("background", [&backgrounds = f_sources.backgrounds] { return plain(backgrounds.names()); }, l_owner);
    f_registry.addArgumentList("dice", [&texts = f_sources.texts] { return plain(texts.dice_faces.keys()); }, l_owner);
    f_registry.addArgumentList("floor", [&world = f_sources.world] { return floors(world); }, l_owner);
    f_registry.addArgumentList("floor_file", [&config = f_sources.config] { return files(config.filePath("floors"), ".json"); }, l_owner);
    f_registry.addArgumentList("pair_layout", [&groups = f_sources.pair_groups] { return plain(groups.layouts()); }, l_owner);
    f_registry.addArgumentList("plugin", [&services = f_sources.services] { return plugins(services); }, l_owner);
    f_registry.addArgumentList("role", [&roles = f_sources.roles] { return plain(roles.roleIds()); }, l_owner);
    f_registry.addArgumentList("rule", [&rules = f_sources.rules] { return plain(rules.names()); }, l_owner);
    f_registry.addArgumentList("testimony", [] { return files("storage/testimony", ".txt"); }, l_owner);

    const QList<ArgumentValue> l_positions{{"wit", "witness"}, {"def", "defense"}, {"pro", "prosecution"}, {"jud", "judge"}, {"hld", "defense helper"}, {"hlp", "prosecution helper"}, {"jur", "jury"}, {"sea", "seance"}};
    f_registry.addArgumentList("position", [l_positions] { return l_positions; }, l_owner);
    const QList<ArgumentValue> l_statuses = plain({"idle", "rp", "casing", "looking-for-players", "recess", "gaming"});
    f_registry.addArgumentList("status", [l_statuses] { return l_statuses; }, l_owner);
    const QList<ArgumentValue> l_sanctions = plain({"mute", "ooc_mute", "block_dj", "block_wtce", "gimp", "disemvowel", "shake", "medieval", "charcurse"});
    f_registry.addArgumentList("sanction", [l_sanctions] { return l_sanctions; }, l_owner);
}

} // namespace akashi::commands
