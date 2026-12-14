#include "server_commands/world_commands.h"

#include "akashi/command_context.h"
#include "akashi/command_spec.h"
#include "akashi/permissions.h"
#include "commands/command_registry.h"
#include "core/world_editor.h"
#include "world/floor.h"
#include "world/world.h"

#include <functional>

namespace akashi::commands {

WorldCommands::WorldCommands(World &f_world, WorldEditor &f_world_editor) :
    m_world(f_world),
    m_world_editor(f_world_editor)
{}

void WorldCommands::cmdCreateArea(CommandContext &f_context)
{
    const QString l_name = f_context.arguments().join(" ");
    const int l_floor_id = m_world.floorIdForArea(f_context.areaId());
    const int l_area_id = m_world_editor.createArea(l_name, l_floor_id);
    if (l_area_id < 0) {
        f_context.reply("That does not look like a usable area name.");
        return;
    }
    f_context.reply("Created area [" + QString::number(l_area_id) + "] " + l_name + " on this floor.");
}

void WorldCommands::cmdCreateFloor(CommandContext &f_context)
{
    const QString l_name = f_context.arguments().join(" ");
    const int l_floor_id = m_world_editor.createFloor(l_name);
    if (l_floor_id < 0) {
        f_context.reply("A floor with that name already exists, or the name is unusable.");
        return;
    }
    f_context.reply("Created floor " + l_name + " with one starter area. Use /floor " + l_name + " to visit it.");
}

void WorldCommands::cmdRenameArea(CommandContext &f_context)
{
    const QString l_name = f_context.arguments().join(" ");
    if (!m_world_editor.renameArea(f_context.areaId(), l_name)) {
        f_context.reply("That does not look like a usable area name.");
        return;
    }
    f_context.replyToArea("This area is now called " + l_name + ".");
}

void WorldCommands::cmdRenameFloor(CommandContext &f_context)
{
    const QString l_name = f_context.arguments().join(" ");
    if (!m_world_editor.renameFloor(m_world.floorIdForArea(f_context.areaId()), l_name)) {
        f_context.reply("A floor with that name already exists, or the name is unusable.");
        return;
    }
    f_context.reply("This floor is now called " + l_name + ".");
}

void WorldCommands::cmdRemoveArea(CommandContext &f_context)
{
    bool l_is_id = false;
    int l_area_id = f_context.argument(0).toInt(&l_is_id);
    if (!l_is_id) {
        l_area_id = m_world.areaNames().indexOf(f_context.arguments().join(" "));
    }
    const QString l_name = m_world.areaName(l_area_id);
    if (auto l_error = m_world_editor.removeArea(l_area_id)) {
        f_context.reply(*l_error);
        return;
    }
    f_context.reply("Removed area " + l_name + ".");
}

void WorldCommands::cmdRemoveFloor(CommandContext &f_context)
{
    bool l_is_id = false;
    const int l_id = f_context.argument(0).toInt(&l_is_id);
    const akashi::Floor *l_floor = l_is_id ? m_world.floorById(l_id) : m_world.floorByName(f_context.arguments().join(" "));
    if (!l_floor) {
        f_context.reply("No floor found with that name or ID. Use /floors to list them.");
        return;
    }
    const QString l_name = l_floor->name;
    if (auto l_error = m_world_editor.removeFloor(l_floor->id)) {
        f_context.reply(*l_error);
        return;
    }
    f_context.reply("Removed floor " + l_name + " and its areas.");
}

void WorldCommands::cmdSaveWorld(CommandContext &f_context)
{
    if (auto l_error = m_world_editor.save()) {
        f_context.reply("Unable to save: " + *l_error);
        return;
    }
    f_context.reply("Saved the floors, areas and their rules to areas.json.");
}

void WorldCommands::cmdLoadWorld(CommandContext &f_context)
{
    if (auto l_error = m_world_editor.reload()) {
        f_context.reply("Unable to reload: " + *l_error);
        return;
    }
    f_context.replyToServer("The floors and areas were reloaded from areas.json.");
}

void WorldCommands::cmdSaveFloor(CommandContext &f_context)
{
    int l_floor_id = m_world.floorIdForArea(f_context.areaId());
    if (f_context.argc() > 0) {
        bool l_is_id = false;
        const int l_id = f_context.argument(0).toInt(&l_is_id);
        const akashi::Floor *l_floor = l_is_id ? m_world.floorById(l_id) : m_world.floorByName(f_context.arguments().join(" "));
        if (!l_floor) {
            f_context.reply("No floor found with that name or ID. Use /floors to list them.");
            return;
        }
        l_floor_id = l_floor->id;
    }
    const QString l_name = m_world.floorById(l_floor_id)->name;
    if (auto l_error = m_world_editor.saveFloor(l_floor_id)) {
        f_context.reply("Unable to save: " + *l_error);
        return;
    }
    f_context.reply("Saved floor " + l_name + " to config/floors. Load it with /loadfloor " + l_name + ".");
}

void WorldCommands::cmdLoadFloor(CommandContext &f_context)
{
    const QString l_name = f_context.arguments().join(" ");
    if (auto l_error = m_world_editor.loadFloor(l_name)) {
        f_context.reply("Unable to load: " + *l_error);
        return;
    }
    f_context.reply("Loaded floor " + l_name + " from its file.");
}

void WorldCommands::registerIn(CommandRegistry &f_registry)
{
    f_registry.registerCommand(
        {.name = QStringLiteral("createarea"), .permissions = {akashi::permission::modify_floors}, .description = QStringLiteral("Creates a new area on this floor."), .arguments = {Argument::rest("name")}},
        std::bind_front(&WorldCommands::cmdCreateArea, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("createfloor"), .permissions = {akashi::permission::modify_floors}, .description = QStringLiteral("Creates a new floor with one starter area."), .arguments = {Argument::rest("name")}},
        std::bind_front(&WorldCommands::cmdCreateFloor, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("renamearea"), .permissions = {akashi::permission::modify_floors}, .description = QStringLiteral("Renames the area you are in."), .arguments = {Argument::rest("name")}},
        std::bind_front(&WorldCommands::cmdRenameArea, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("renamefloor"), .permissions = {akashi::permission::modify_floors}, .description = QStringLiteral("Renames the floor you are on."), .arguments = {Argument::rest("name")}},
        std::bind_front(&WorldCommands::cmdRenameFloor, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("removearea"), .permissions = {akashi::permission::modify_floors}, .description = QStringLiteral("Removes an empty area; later area IDs shift down."), .arguments = {Argument::rest("area").from("area").meaning("the name or ID of an area")}},
        std::bind_front(&WorldCommands::cmdRemoveArea, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("removefloor"), .permissions = {akashi::permission::modify_floors}, .description = QStringLiteral("Removes a floor whose areas are all empty."), .arguments = {Argument::rest("floor").from("floor").meaning("the name or ID of a floor")}},
        std::bind_front(&WorldCommands::cmdRemoveFloor, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("saveworld"), .aliases = {QStringLiteral("saveareas")}, .permissions = {akashi::permission::modify_floors}, .description = QStringLiteral("Saves every floor, area and their rules to areas.json.")},
        std::bind_front(&WorldCommands::cmdSaveWorld, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("loadworld"), .aliases = {QStringLiteral("loadareas")}, .permissions = {akashi::permission::modify_floors}, .description = QStringLiteral("Rebuilds every floor and area from areas.json.")},
        std::bind_front(&WorldCommands::cmdLoadWorld, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("savefloor"), .permissions = {akashi::permission::modify_floors}, .description = QStringLiteral("Saves one floor to its own file under config/floors."), .arguments = {Argument::rest("floor").from("floor").orNothing().meaning("the name or ID of a floor")}},
        std::bind_front(&WorldCommands::cmdSaveFloor, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("loadfloor"), .permissions = {akashi::permission::modify_floors}, .description = QStringLiteral("Loads a floor file, replacing a same-named floor or adding a new one."), .arguments = {Argument::rest("name").from("floor_file")}},
        std::bind_front(&WorldCommands::cmdLoadFloor, this), QStringLiteral("core"));
}

} // namespace akashi::commands
