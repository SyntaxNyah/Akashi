#include "server_commands/area_commands.h"

#include "akashi/command_context.h"
#include "akashi/command_spec.h"
#include "akashi/permissions.h"
#include "commands/command_registry.h"
#include "core/actions/area_actions.h"
#include "core/actions/background_actions.h"
#include "core/actions/movement_actions.h"
#include "core/client_identity.h"
#include "core/client_person.h"
#include "core/player_directory.h"
#include "server_commands/command_helpers.h"
#include "world/area.h"
#include "world/floor.h"
#include "world/world.h"

#include <QRegularExpression>

#include <functional>
#include <optional>

namespace akashi::commands {

AreaCommands::AreaCommands(AreaActions &f_area_actions, BackgroundActions &f_background_actions, MovementActions &f_movement_actions, const PlayerDirectory &f_players, World &f_world) :
    m_area_actions(f_area_actions),
    m_background_actions(f_background_actions),
    m_movement_actions(f_movement_actions),
    m_players(f_players),
    m_world(f_world)
{}

QStringList AreaCommands::buildAreaList(CommandContext &f_context, int f_area_index)
{
    akashi::Area *l_area = m_world.areaById(f_area_index);
    QStringList l_entries;

    l_entries.append("=== " + m_world.areaName(f_area_index) + " ===");
    switch (l_area->lockState()) {
    case akashi::Area::LockState::Locked:
        l_entries.append("[LOCKED]");
        break;
    case akashi::Area::LockState::Spectatable:
        l_entries.append("[SPECTATABLE]");
        break;
    case akashi::Area::LockState::Free:
        break;
    }
    l_entries.append("[" + QString::number(l_area->playerCount()) + " users][" + l_area->status() + "]");

    const QList<ClientIdentity *> l_identities = m_players.identities();
    for (const ClientIdentity *l_identity : l_identities) {
        if (l_identity->areaId() == f_area_index && l_identity->person().isJoined()) {
            QString l_char_entry = "[" + QString::number(l_identity->id()) + "] " + l_identity->character();
            if (l_identity->character().isEmpty()) {
                l_char_entry += "Spectator";
            }
            if (!l_identity->showname().isEmpty()) {
                l_char_entry += " (" + l_identity->showname() + ")";
            }
            if (l_area->owners().contains(l_identity->id())) {
                l_char_entry.insert(0, "[CM] ");
            }
            if (f_context.canPerform(akashi::permission::see_ipids)) {
                l_char_entry += " (" + l_identity->person().ipid + ", " + (l_identity->person().software.isEmpty() ? QString("unknown client") : l_identity->person().software) + "): " + l_identity->oocName();
            }
            l_entries.append(l_char_entry);
        }
    }
    return l_entries;
}

void AreaCommands::cmdGetArea(CommandContext &f_context)
{
    QStringList l_entries = buildAreaList(f_context, f_context.areaId());
    f_context.reply(l_entries.join("\n"));
}

void AreaCommands::cmdGetAreas(CommandContext &f_context)
{
    QStringList l_entries;
    l_entries.append("\n== Currently Online: " + QString::number(m_players.joinedCount()) + " ==");
    for (int i = 0; i < m_world.areaCount(); i++) {
        if (m_world.areaById(i)->playerCount() > 0) {
            l_entries.append(buildAreaList(f_context, i));
        }
    }
    f_context.reply(l_entries.join("\n"));
}

void AreaCommands::cmdArea(CommandContext &f_context)
{
    if (auto l_new_area = f_context.argumentAsInt(0)) {
        if (*l_new_area < 0 || *l_new_area >= m_world.areaCount()) {
            f_context.reply("That does not look like a valid area ID.");
            return;
        }
        replyWith(f_context, m_movement_actions.changeArea(f_context.identity().actor(), {*l_new_area}));
    }
    else {
        f_context.reply("That does not look like a valid area ID.");
    }
}

void AreaCommands::cmdCm(CommandContext &f_context)
{
    const QList<int> l_owners = f_context.area()->owners();
    int l_owner = f_context.identityId();
    if (l_owners.isEmpty()) {
        // The first one needs area.cm, from a role or from the area itself.
        if (!f_context.canPerform(f_context.escalatesTo())) {
            f_context.reply("This area does not offer CM. Ask a moderator, or check /why cm.");
            return;
        }
    }
    else if (!l_owners.contains(f_context.identityId())) {
        f_context.reply("You cannot become a CM in this area when someone else is. You must be CM'ed by an existing one.");
        return;
    }
    else if (f_context.argc() == 1) {
        const auto l_target = f_context.resolveTarget();
        if (!l_target) {
            return;
        }
        l_owner = l_target->identityId();
    }
    else {
        f_context.reply("You are already a CM in this area.");
        return;
    }
    replyWith(f_context, m_area_actions.changeOwner(f_context.identity().actor(), f_context.areaId(), {l_owner, true}));
}

void AreaCommands::cmdUncmOwn(CommandContext &f_context)
{
    const QList<int> l_owners = f_context.area()->owners();
    if (!l_owners.contains(f_context.identityId())) {
        f_context.reply(l_owners.isEmpty() ? "There are no CMs in this area." : "You are not a CM in this area.");
        return;
    }
    const Outcome l_outcome = m_area_actions.changeOwner(f_context.identity().actor(), f_context.areaId(), {f_context.identityId(), false});
    f_context.reply(l_outcome.is_done ? "You are no longer CM in this area." : l_outcome.text);
}

void AreaCommands::cmdUncmOther(CommandContext &f_context)
{
    const QList<int> l_owners = f_context.area()->owners();
    if (l_owners.isEmpty()) {
        f_context.reply("There are no CMs in this area.");
        return;
    }
    const auto l_remove = [&](int f_owner) { return m_area_actions.changeOwner(f_context.identity().actor(), f_context.areaId(), {f_owner, false}); };

    if (f_context.argument(0) == "all") {
        for (const int l_owner : l_owners) {
            if (l_owner == f_context.identityId()) {
                continue;
            }
            // Those before stay removed.
            const Outcome l_outcome = l_remove(l_owner);
            if (!l_outcome.is_done) {
                f_context.reply(l_outcome.text);
                return;
            }
            if (ClientIdentity *l_target = m_players.identityById(l_owner)) {
                l_target->sendServerMessage("You have been unCMed.");
            }
        }
        f_context.reply("All CMs except yourself have been unCMed.");
        return;
    }

    const auto l_named = f_context.resolveTarget();
    if (!l_named) {
        return;
    }
    const int l_owner = l_named->identityId();
    const Outcome l_outcome = l_remove(l_owner);
    ClientIdentity *l_target = m_players.identityById(l_owner);
    if (!l_outcome.is_done || !l_target) {
        f_context.reply(l_outcome.text);
        return;
    }
    f_context.reply(l_target->oocName() + " was successfully unCMed.");
    l_target->sendServerMessage("You have been unCMed by a moderator.");
}

// Tells the caller, the action tells the player.
void AreaCommands::changeInvitation(CommandContext &f_context, int f_player, bool f_invited)
{
    const Outcome l_outcome = m_area_actions.changeInvitation(f_context.identity().actor(), f_context.areaId(), {f_player, f_invited});
    f_context.reply(l_outcome.is_done ? (f_invited ? "You invited ID " : "You uninvited ID ") + QString::number(f_player) : l_outcome.text);
}

void AreaCommands::cmdInvite(CommandContext &f_context)
{
    if (const auto l_target = f_context.resolveTarget()) {
        changeInvitation(f_context, l_target->identityId(), true);
    }
}

void AreaCommands::cmdUninvite(CommandContext &f_context)
{
    const auto l_target = f_context.resolveTarget();
    if (!l_target) {
        return;
    }
    if (f_context.targetIsImmune(l_target->identityId())) {
        f_context.reply("You cannot uninvite a CM!");
        return;
    }
    changeInvitation(f_context, l_target->identityId(), false);
}

void AreaCommands::cmdAreaLock(CommandContext &f_context)
{
    replyWith(f_context, m_area_actions.changeLock(f_context.identity().actor(), f_context.areaId(), {akashi::Area::LockState::Locked}));
}

void AreaCommands::cmdAreaSpectate(CommandContext &f_context)
{
    replyWith(f_context, m_area_actions.changeLock(f_context.identity().actor(), f_context.areaId(), {akashi::Area::LockState::Spectatable}));
}

void AreaCommands::cmdAreaUnlock(CommandContext &f_context)
{
    replyWith(f_context, m_area_actions.changeLock(f_context.identity().actor(), f_context.areaId(), {akashi::Area::LockState::Free}));
}

void AreaCommands::cmdAreaKick(CommandContext &f_context)
{
    akashi::Area *l_area = f_context.area();

    int target_area_id = 0;

    if (f_context.argc() >= 2) {
        // The cross-area form's gamemaster-AND-kick permissions are the variant's
        // requirement group; only the argument shape is checked here.
        bool ok;
        target_area_id = f_context.argument(1).toInt(&ok);
        if (!ok || target_area_id < 0 || target_area_id >= m_world.areaCount()) {
            f_context.reply("That does not look like a valid area ID.");
            return;
        }
    }

    akashi::Area *target_area = m_world.areaById(target_area_id);
    // Returns why it did not work.
    const auto l_kick = [&](ClientIdentity &f_identity) -> Refusal {
        const Outcome l_outcome = m_movement_actions.changeArea(f_identity.actor(), {target_area_id});
        if (!l_outcome.is_done) {
            return "Client " + QString::number(f_identity.id()) + " could not be kicked to area " + target_area->displayName() + ": " + l_outcome.text;
        }
        l_area->uninvite(f_identity.id());
        f_identity.sendServerMessage("You have been kicked to area " + target_area->displayName() + ".");
        return std::nullopt;
    };

    if (f_context.argument(0) == "all") {
        QStringList l_problems;
        const QList<ClientIdentity *> l_identities = m_players.identities();
        for (ClientIdentity *l_identity : l_identities) {
            if (l_identity->areaId() == f_context.areaId() && l_identity->id() != f_context.identityId()) {
                if (!f_context.targetIsImmune(l_identity->id())) {
                    if (const Refusal l_problem = l_kick(*l_identity)) {
                        l_problems.append(*l_problem);
                    }
                }
            }
        }
        f_context.reply(l_problems.isEmpty() ? "All clients kicked to area " + target_area->displayName() + "." : l_problems.join('\n'));
        return;
    }

    const auto l_target = f_context.resolveTarget();
    if (!l_target) {
        return;
    }
    if (f_context.targetIsImmune(l_target->identityId())) {
        f_context.reply("You cannot kick another CM!");
        return;
    }
    ClientIdentity *l_client_to_kick = m_players.identityById(l_target->identityId());
    if (l_client_to_kick->areaId() != f_context.areaId()) {
        f_context.reply("That client is not in this area.");
        return;
    }
    if (const Refusal l_problem = l_kick(*l_client_to_kick)) {
        f_context.reply(*l_problem);
        return;
    }
    f_context.reply("Client " + QString::number(l_target->identityId()) + " kicked to area " + target_area->displayName() + ".");
}

void AreaCommands::cmdBackground(CommandContext &f_context)
{
    replyWith(f_context, m_background_actions.change(f_context.identity().actor(), f_context.areaId(), {f_context.arguments().join(" ")}));
}

void AreaCommands::cmdSide(CommandContext &f_context)
{
    replyWith(f_context, m_background_actions.changeSide(f_context.identity().actor(), f_context.areaId(), {f_context.arguments().join(" ")}));
}

void AreaCommands::cmdLockBackground(CommandContext &f_context)
{
    replyWith(f_context, m_area_actions.changeSetting(f_context.identity().actor(), f_context.areaId(), {"background_locked", true}));
}

void AreaCommands::cmdUnlockBackground(CommandContext &f_context)
{
    replyWith(f_context, m_area_actions.changeSetting(f_context.identity().actor(), f_context.areaId(), {"background_locked", false}));
}

void AreaCommands::cmdStatus(CommandContext &f_context)
{
    replyWith(f_context, m_area_actions.changeStatus(f_context.identity().actor(), f_context.areaId(), {f_context.argument(0)}));
}

static void cmdJudgeLog(CommandContext &f_context)
{
    akashi::Area *l_area = f_context.area();
    if (l_area->judgelog().isEmpty()) {
        f_context.reply("There have been no judge actions in this area.");
        return;
    }
    QString l_message = l_area->judgelog().join("\n");
    if (f_context.canPerform(akashi::permission::see_real_names) && f_context.canPerform(akashi::permission::see_ipids)) {
        f_context.reply(l_message);
    }
    else {
        static const QRegularExpression s_parenthetical("[(].*[)]");
        QString filteredmessage = l_message.remove(s_parenthetical);
        f_context.reply(filteredmessage);
    }
}

void AreaCommands::cmdIgnoreBgList(CommandContext &f_context)
{
    toggleSetting(f_context, m_area_actions, "ignore_background_list", "BG list in this area is now ", "ignored.", "enforced.");
}

void AreaCommands::changeMessage(CommandContext &f_context, const QString &f_message)
{
    replyWith(f_context, m_area_actions.changeMessage(f_context.identity().actor(), f_context.areaId(), {f_message}));
}

void AreaCommands::cmdAreaMessage(CommandContext &f_context)
{
    if (f_context.argc() == 0) {
        f_context.reply(f_context.area()->areaMessage());
        return;
    }
    changeMessage(f_context, f_context.arguments().join(" "));
}

void AreaCommands::cmdToggleMessage(CommandContext &f_context)
{
    toggleSetting(f_context, m_area_actions, "send_area_message_on_join", "Sending message on area join is now ", "enabled.", "disabled.");
}

void AreaCommands::cmdClearMessage(CommandContext &f_context)
{
    changeMessage(f_context, QString());
    if (f_context.area()->sendAreaMessageOnJoin()) {
        cmdToggleMessage(f_context);
    }
}

void AreaCommands::cmdToggleWtce(CommandContext &f_context)
{
    toggleSetting(f_context, m_area_actions, "wtce_allowed", "Using testimony animations is now ", "enabled.", "disabled.");
}

void AreaCommands::cmdToggleShouts(CommandContext &f_context)
{
    toggleSetting(f_context, m_area_actions, "shouts_allowed", "Using shouts is now ", "enabled.", "disabled.");
}

void AreaCommands::cmdFloors(CommandContext &f_context)
{
    if (!f_context.arguments().isEmpty()) {
        cmdFloor(f_context);
        return;
    }
    QStringList l_lines;
    l_lines.append("== Floors ==");
    for (int i = 0; i < m_world.floorCount(); i++) {
        const akashi::Floor *l_floor = m_world.floorById(i);
        QStringList l_area_names;
        for (int l_aid : l_floor->area_ids) {
            l_area_names.append(m_world.areaName(l_aid));
        }
        l_lines.append("[" + QString::number(i) + "] " + l_floor->name + ": " + l_area_names.join(", "));
    }
    f_context.reply(l_lines.join("\n"));
}

void AreaCommands::cmdFloor(CommandContext &f_context)
{
    QString l_arg = f_context.argument(0);

    const akashi::Floor *l_floor = nullptr;
    bool l_ok = false;
    int l_id = l_arg.toInt(&l_ok);
    if (l_ok) {
        l_floor = m_world.floorById(l_id);
    }
    else {
        l_floor = m_world.floorByName(l_arg);
    }

    if (!l_floor) {
        f_context.reply("No floor found with that name or ID. Use /floors to list them.");
        return;
    }
    if (l_floor->area_ids.isEmpty()) {
        f_context.reply("That floor has no areas.");
        return;
    }

    replyWith(f_context, m_movement_actions.changeArea(f_context.identity().actor(), {l_floor->area_ids.first()}));
}

void AreaCommands::cmdWebfiles(CommandContext &f_context)
{
    const QList<ClientIdentity *> l_identities = m_players.identities();
    QStringList l_weblinks;
    for (ClientIdentity *l_identity : l_identities) {
        if (l_identity->iniswap.isEmpty() || l_identity->areaId() != f_context.areaId()) {
            continue;
        }

        if (l_identity->character().toLower() != l_identity->iniswap.toLower()) {
            l_weblinks.append("https://attorneyonline.github.io/webDownloader/index.html?char=" + l_identity->iniswap);
        }
    }
    f_context.reply("Character files:\n" + l_weblinks.join("\n"));
}

void AreaCommands::cmdMedievalMode(CommandContext &f_context)
{
    toggleSetting(f_context, m_area_actions, "medieval_mode");
}

void AreaCommands::cmdAllowBlankposting(CommandContext &f_context)
{
    toggleSetting(f_context, m_area_actions, "blankposting_allowed");
}

void AreaCommands::cmdForceNointPres(CommandContext &f_context)
{
    toggleSetting(f_context, m_area_actions, "force_immediate", "Forced immediate text processing in this area is now ", "on.", "off.");
}

void AreaCommands::cmdAllowIniswap(CommandContext &f_context)
{
    toggleSetting(f_context, m_area_actions, "iniswap_allowed", "Iniswapping in this area is now ", "allowed.", "disallowed.");
}

void AreaCommands::registerIn(CommandRegistry &f_registry)
{
    f_registry.registerCommand(
        {.name = QStringLiteral("getarea"), .aliases = {QStringLiteral("ga")}, .permissions = {akashi::permission::area_getarea}, .description = QStringLiteral("Lists all clients in the area you are in.")},
        std::bind_front(&AreaCommands::cmdGetArea, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("getareas"), .aliases = {QStringLiteral("gas")}, .permissions = {akashi::permission::area_getareas}, .description = QStringLiteral("Lists all clients in all areas.")},
        std::bind_front(&AreaCommands::cmdGetAreas, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("area"), .permissions = {akashi::permission::area_area}, .description = QStringLiteral("Moves you to the area with the given ID."), .arguments = {Argument::number("id").atLeast(0).from("area")}},
        std::bind_front(&AreaCommands::cmdArea, this), QStringLiteral("core"));

    {
        // The walk-in claim is a declared escalation, so /why and /help
        // tell the truth about it instead of a check hiding in the body.
        CommandSpec l_cm;
        l_cm.name = QStringLiteral("cm");
        l_cm.permissions = {akashi::permission::user};
        l_cm.arguments = {Argument::text("id").from("person").meaning("the ID of a player").orNothing()};
        l_cm.description = QStringLiteral("Claims CM or adds another client as CM.");
        l_cm.escalates_to = akashi::permission::area_cm;
        l_cm.escalates_when = QStringLiteral("claiming an empty area");
        f_registry.registerCommand(l_cm, std::bind_front(&AreaCommands::cmdCm, this), QStringLiteral("core"));
    }

    CommandSpec l_uncm;
    l_uncm.name = QStringLiteral("uncm");
    l_uncm.usage = QStringLiteral("/uncm [id|all]");
    l_uncm.description = QStringLiteral("Removes CM status from yourself or another client.");
    l_uncm.variants = {
        {QStringLiteral("own"), 0, 0, {akashi::permission::area_cm}, QStringLiteral("/uncm"), QStringLiteral("Removes your own CM status."), std::bind_front(&AreaCommands::cmdUncmOwn, this)},
        {.id = QStringLiteral("other"), .permissions = {akashi::permission::area_uncm}, .description = QStringLiteral("Removes another client's CM status, or every CM's except yours."), .handler = std::bind_front(&AreaCommands::cmdUncmOther, this), .arguments = {Argument::text("id").from("person").suggesting({"all"}).meaning("the ID of a player, or all")}},
    };
    f_registry.registerCommand(l_uncm, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("invite"), .permissions = {akashi::permission::cm_invite}, .description = QStringLiteral("Invites a client to the area."), .arguments = {Argument::of("person", "person")}},
        std::bind_front(&AreaCommands::cmdInvite, this), QStringLiteral("core"));

    {
        CommandSpec l_uninvite;
        l_uninvite.name = QStringLiteral("uninvite");
        l_uninvite.permissions = {akashi::permission::cm_uninvite};
        l_uninvite.arguments = {Argument::of("person", "person")};
        l_uninvite.description = QStringLiteral("Removes a client from the area invite list.");
        l_uninvite.target_immune_if = akashi::permission::area_cm;
        f_registry.registerCommand(l_uninvite, std::bind_front(&AreaCommands::cmdUninvite, this), QStringLiteral("core"));
    }

    f_registry.registerCommand(
        {.name = QStringLiteral("area_lock"), .aliases = {QStringLiteral("lock_area"), QStringLiteral("lock")}, .permissions = {akashi::permission::cm_lock}, .description = QStringLiteral("Locks the area so only invited clients may enter.")},
        std::bind_front(&AreaCommands::cmdAreaLock, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("area_spectate"), .aliases = {QStringLiteral("spectatable")}, .permissions = {akashi::permission::cm_spectate}, .description = QStringLiteral("Sets the area to spectate-only mode.")},
        std::bind_front(&AreaCommands::cmdAreaSpectate, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("area_unlock"), .aliases = {QStringLiteral("unlock_area"), QStringLiteral("unlock")}, .permissions = {akashi::permission::cm_unlock}, .description = QStringLiteral("Unlocks the area.")},
        std::bind_front(&AreaCommands::cmdAreaUnlock, this), QStringLiteral("core"));

    {
        // The cross-area form needs gamemaster AND kick - an all-of group,
        // declared instead of hidden in the handler body.
        CommandSpec l_area_kick;
        l_area_kick.name = QStringLiteral("area_kick");
        l_area_kick.aliases = {QStringLiteral("kick_area"), QStringLiteral("areakick")};
        l_area_kick.usage = QStringLiteral("/area_kick <id|all> [area]");
        l_area_kick.description = QStringLiteral("Kicks a client or all non-CMs from the area.");
        l_area_kick.target_immune_if = akashi::permission::area_cm;
        const Argument l_who = Argument::text("id").from("person").suggesting({"all"}).meaning("the ID of a player, or all");
        l_area_kick.variants = {
            {.id = QStringLiteral("own_area"), .permissions = {akashi::permission::cm_kick}, .description = QStringLiteral("Kicks to the first area."), .handler = std::bind_front(&AreaCommands::cmdAreaKick, this), .arguments = {l_who}},
            {.id = QStringLiteral("cross_area"), .permissions = akashi::RequiredPermissions::allOf({akashi::permission::area_cm, akashi::permission::kick}), .description = QStringLiteral("Kicks to a specific area."), .handler = std::bind_front(&AreaCommands::cmdAreaKick, this), .arguments = {l_who, Argument::number("area").atLeast(0).from("area")}},
        };
        f_registry.registerCommand(l_area_kick, QStringLiteral("core"));
    }

    f_registry.registerCommand(
        {.name = QStringLiteral("background"), .aliases = {QStringLiteral("bg")}, .permissions = {akashi::permission::area_background}, .description = QStringLiteral("Changes the background of the area."), .arguments = {Argument::rest("name").from("background")}},
        std::bind_front(&AreaCommands::cmdBackground, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("side"), .permissions = {akashi::permission::cm_side}, .description = QStringLiteral("Locks or unlocks the background side."), .arguments = {Argument::rest("name").from("position").orNothing()}},
        std::bind_front(&AreaCommands::cmdSide, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("lock_background"), .aliases = {QStringLiteral("lock_bg"), QStringLiteral("lockbg"), QStringLiteral("bglock")}, .permissions = {akashi::permission::cm_lock_background}, .description = QStringLiteral("Locks the background in the area.")},
        std::bind_front(&AreaCommands::cmdLockBackground, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("unlock_background"), .aliases = {QStringLiteral("unlock_bg"), QStringLiteral("unlockbg"), QStringLiteral("bgunlock")}, .permissions = {akashi::permission::cm_unlock_background}, .description = QStringLiteral("Unlocks the background in the area.")},
        std::bind_front(&AreaCommands::cmdUnlockBackground, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("status"), .permissions = {akashi::permission::area_status}, .description = QStringLiteral("Changes the status of the area."), .arguments = {Argument::text("status").from("status")}},
        std::bind_front(&AreaCommands::cmdStatus, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("judgelog"), .permissions = {akashi::permission::cm_judgelog}, .description = QStringLiteral("Displays the judge log for the area.")},
        cmdJudgeLog, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("ignore_bglist"), .aliases = {QStringLiteral("ignorebglist")}, .permissions = {akashi::permission::ignore_background_list}, .description = QStringLiteral("Toggles whether the background list is enforced."), .arguments = {onOrOff()}},
        std::bind_front(&AreaCommands::cmdIgnoreBgList, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("areamessage"), .permissions = {akashi::permission::cm_areamessage}, .description = QStringLiteral("Views or sets the area message."), .arguments = {Argument::rest("message").orNothing()}},
        std::bind_front(&AreaCommands::cmdAreaMessage, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("togglemessage"), .permissions = {akashi::permission::cm_togglemessage}, .description = QStringLiteral("Toggles sending the area message on join."), .arguments = {onOrOff()}},
        std::bind_front(&AreaCommands::cmdToggleMessage, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("clearmessage"), .permissions = {akashi::permission::cm_clearmessage}, .description = QStringLiteral("Clears the area message.")},
        std::bind_front(&AreaCommands::cmdClearMessage, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("toggle_wtce"), .aliases = {QStringLiteral("togglewtce")}, .permissions = {akashi::permission::cm_toggle_wtce}, .description = QStringLiteral("Toggles testimony animations in the area."), .arguments = {onOrOff()}},
        std::bind_front(&AreaCommands::cmdToggleWtce, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("toggle_shouts"), .aliases = {QStringLiteral("toggleshouts")}, .permissions = {akashi::permission::cm_toggle_shouts}, .description = QStringLiteral("Toggles shouts in the area."), .arguments = {onOrOff()}},
        std::bind_front(&AreaCommands::cmdToggleShouts, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("allow_blankposting"), .aliases = {QStringLiteral("allowblankposting")}, .permissions = {akashi::permission::chat_moderator}, .description = QStringLiteral("Toggles blankposting in the area."), .arguments = {onOrOff()}},
        std::bind_front(&AreaCommands::cmdAllowBlankposting, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("force_noint_pres"), .aliases = {QStringLiteral("forceimmediate")}, .permissions = {akashi::permission::cm_force_noint_pres}, .description = QStringLiteral("Toggles forced immediate text processing."), .arguments = {onOrOff()}},
        std::bind_front(&AreaCommands::cmdForceNointPres, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("allow_iniswap"), .aliases = {QStringLiteral("allowiniswap")}, .permissions = {akashi::permission::cm_allow_iniswap}, .description = QStringLiteral("Toggles iniswap permission in the area."), .arguments = {onOrOff()}},
        std::bind_front(&AreaCommands::cmdAllowIniswap, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("medievalmode"), .aliases = {"medieval_mode"}, .permissions = {permission::sanction_medieval}, .description = QStringLiteral("Toggles medieval mode in the area."), .arguments = {onOrOff()}},
        std::bind_front(&AreaCommands::cmdMedievalMode, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("floors"), .permissions = {akashi::permission::area_floors}, .description = QStringLiteral("Lists all floors and their areas.")},
        std::bind_front(&AreaCommands::cmdFloors, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("floor"), .permissions = {akashi::permission::area_floor}, .description = QStringLiteral("Moves you to the first area on the given floor."), .arguments = {Argument::text("floor").from("floor").meaning("the name or ID of a floor")}},
        std::bind_front(&AreaCommands::cmdFloor, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("webfiles"), .permissions = {akashi::permission::area_webfiles}, .description = QStringLiteral("Lists download links for iniswapped characters.")},
        std::bind_front(&AreaCommands::cmdWebfiles, this), QStringLiteral("core"));
}

} // namespace akashi::commands
