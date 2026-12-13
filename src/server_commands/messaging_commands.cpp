#include "server_commands/messaging_commands.h"

#include "akashi/command_context.h"
#include "akashi/command_spec.h"
#include "akashi/event.h"
#include "akashi/permissions.h"
#include "core/client_session.h"
#include "core/command_service.h"
#include "core/server_context.h"
#include "core/server_settings.h"
#include "packets/text_utils.h"
#include "protocol/ao2/chat.h"
#include "protocol/packet.h"
#include "server_commands/moderation_commands.h"
#include "shared/random.h"
#include "world/area.h"

#include <optional>
#include <utility>

namespace akashi::commands {

// Announce a message that left the sender's area outside the placed ic/ooc
// events - global chat, adverts, PMs, the CM area-broadcasts. The placeless
// global_message_sent event lets observers like the automated moderator
// count it toward the same flood and repeat windows as ordinary chat.
static void announceGlobalMessage(CommandContext &f_context, const QString &f_channel, const QString &f_message)
{
    akashi::GlobalMessageEvent l_event;
    l_event.client_session_id = f_context.clientId();
    l_event.ipid = f_context.ipid();
    l_event.char_name = f_context.character();
    l_event.ooc_name = f_context.name();
    l_event.channel = f_channel;
    l_event.message = f_message;
    f_context.server()->publishEvent(akashi::GlobalMessageEvent::id, akashi::eventToMap(l_event),
                                     l_event.player_state_id, l_event.client_session_id);
}

void cmdPos(CommandContext &f_context)
{
    akashi::ClientSession *l_self = f_context.server()->clientById(f_context.clientId());
    l_self->changePosition(f_context.argument(0));
}

void cmdForcePos(CommandContext &f_context)
{
    bool ok;
    QList<akashi::ClientSession *> l_targets;
    int l_target_id = f_context.argument(1).toInt(&ok);
    int l_forced_clients = 0;
    if (!ok && f_context.argument(1) != "*") {
        f_context.reply("That does not look like a valid ID.");
        return;
    }
    else if (ok) {
        akashi::ClientSession *l_target_client = f_context.server()->clientById(l_target_id);
        if (l_target_client != nullptr)
            l_targets.append(l_target_client);
        else {
            f_context.reply("Target ID not found!");
            return;
        }
    }
    else if (f_context.argument(1) == "*") {
        const QVector<akashi::ClientSession *> l_clients = f_context.server()->clients();
        for (akashi::ClientSession *l_client : l_clients) {
            if (l_client->areaId() == f_context.areaId())
                l_targets.append(l_client);
        }
    }
    for (akashi::ClientSession *l_target : l_targets) {
        l_target->sendServerMessage("Position forcibly changed by CM.");
        l_target->changePosition(f_context.argument(0));
        l_forced_clients++;
    }
    // The summary echoes what was actually stored, not the raw argument.
    f_context.reply("Forced " + QString::number(l_forced_clients) + " into pos " + akashi::sanitizePosition(f_context.argument(0)) + ".");
}

void cmdG(CommandContext &f_context)
{
    QString l_sender_name = f_context.name();
    QString l_sender_area = f_context.areaName();
    QString l_sender_message = f_context.arguments().join(" ");
    const akashi::Packet l_mod_packet = ao2::ChatToClient{.name = "[G][" + f_context.ipid() + "][" + l_sender_area + "]" + l_sender_name, .message = l_sender_message}.write();
    const akashi::Packet l_user_packet = ao2::ChatToClient{.name = "[G][" + l_sender_area + "]" + l_sender_name, .message = l_sender_message}.write();
    f_context.server()->broadcast(l_user_packet, l_mod_packet, ServerContext::TARGET_TYPE::AUTHENTICATED);
    announceGlobalMessage(f_context, QStringLiteral("global"), l_sender_message);
}

void cmdNeed(CommandContext &f_context)
{
    QString l_sender_area = f_context.areaName();
    QString l_sender_message = f_context.arguments().join(" ");
    f_context.server()->broadcast(ao2::ChatToClient{.name = f_context.server()->serverNickname(), .message = "=== Advert ===\n[" + l_sender_area + "] needs " + l_sender_message + "."}.write(), ServerContext::TARGET_TYPE::ADVERT);
    announceGlobalMessage(f_context, QStringLiteral("advert"), l_sender_message);
}

void cmdSwitch(CommandContext &f_context)
{
    akashi::ClientSession *l_self = f_context.server()->clientById(f_context.clientId());
    int l_selected_char_id = f_context.server()->characterId(f_context.arguments().join(" "));
    if (l_selected_char_id == -1) {
        f_context.reply("That does not look like a valid character.");
        return;
    }
    if (auto l_refused = l_self->takeCharacter(l_selected_char_id)) {
        // A rule speaks its own reason; the mechanism refuses silently and
        // keeps this door's traditional answer.
        f_context.reply(l_refused->isEmpty() ? QStringLiteral("The character you picked is either taken or invalid.") : *l_refused);
    }
}

void cmdRandomChar(CommandContext &f_context)
{
    akashi::ClientSession *l_self = f_context.server()->clientById(f_context.clientId());
    akashi::Area *l_area = f_context.server()->areaById(f_context.areaId());

    // Collect the free characters in one pass. The old retry loop drew random
    // ids until one was free, which never terminated once every character was
    // taken - one command could hang the whole single-threaded server.
    const QList<int> l_taken = l_area->charactersTaken();
    QList<int> l_free;
    const int l_count = f_context.server()->characterCount();
    for (int i = 0; i < l_count; i++) {
        if (!l_taken.contains(i)) {
            l_free.append(i);
        }
    }
    if (l_free.isEmpty()) {
        f_context.reply("Every character in this area is already taken.");
        return;
    }

    const int l_selected_char_id = randomEntry(l_free);
    if (auto l_refused = l_self->takeCharacter(l_selected_char_id); l_refused && !l_refused->isEmpty()) {
        f_context.reply(*l_refused);
    }
}

void cmdToggleGlobal(CommandContext &f_context)
{
    akashi::ClientSession *l_self = f_context.server()->clientById(f_context.clientId());
    l_self->setGlobalEnabled(!l_self->isGlobalEnabled());
    QString l_str_en = l_self->isGlobalEnabled() ? "shown" : "hidden";
    f_context.reply("Global chat set to " + l_str_en);
}

void cmdPM(CommandContext &f_context)
{
    akashi::ClientSession *l_target_client = targetClient(f_context);
    if (l_target_client == nullptr) {
        return;
    }
    if (l_target_client->isPmMuted()) {
        f_context.reply("That user is not recieving PMs.");
        return;
    }
    QStringList l_rest = f_context.arguments().mid(1);
    QString l_message = l_rest.join(" ");
    l_target_client->sendServerMessage("Message from " + f_context.name() + " (" + QString::number(f_context.clientId()) + "): " + l_message);
    f_context.reply("PM sent to " + QString::number(l_target_client->clientId()) + ". Message: " + l_message);
    announceGlobalMessage(f_context, QStringLiteral("pm"), l_message);
}

void cmdAnnounce(CommandContext &f_context)
{
    f_context.replyToServer("=== Announcement ===\r\n" + f_context.arguments().join(" ") + "\r\n=============");
}

void cmdM(CommandContext &f_context)
{
    QString l_sender_name = f_context.name();
    QString l_sender_message = f_context.arguments().join(" ");
    f_context.server()->broadcast(ao2::ChatToClient{.name = "[M]" + l_sender_name, .message = l_sender_message}.write(), ServerContext::TARGET_TYPE::MODCHAT);
}

void cmdGM(CommandContext &f_context)
{
    QString l_sender_name = f_context.name();
    QString l_sender_area = f_context.areaName();
    QString l_sender_message = f_context.arguments().join(" ");
    f_context.server()->broadcast(ao2::ChatToClient{.name = "[G][" + l_sender_area + "]" + "[" + l_sender_name + "][M]", .message = l_sender_message}.write(), ServerContext::TARGET_TYPE::MODCHAT);
}

void cmdLM(CommandContext &f_context)
{
    QString l_sender_name = f_context.name();
    QString l_sender_message = f_context.arguments().join(" ");
    f_context.server()->broadcast(ao2::ChatToClient{.name = "[" + l_sender_name + "][M]", .message = l_sender_message}.write(), f_context.areaId());
}

void cmdGimp(CommandContext &f_context)
{
    sanctionTarget(f_context, sanction::gimped, "That player is already gimped!", "Gimped player.", "You have been gimped!");
}

void cmdUngimp(CommandContext &f_context)
{
    unsanctionTarget(f_context, sanction::gimped, "That player is not gimped!", "Ungimped player.", "A moderator has ungimped you!");
}

void cmdDisemvowel(CommandContext &f_context)
{
    sanctionTarget(f_context, sanction::disemvoweled, "That player is already disemvoweled!", "Disemvoweled player.", "You have been disemvoweled!");
}

void cmdUnDisemvowel(CommandContext &f_context)
{
    unsanctionTarget(f_context, sanction::disemvoweled, "That player is not disemvoweled!", "Undisemvoweled player.", "A moderator has undisemvoweled you!");
}

void cmdShake(CommandContext &f_context)
{
    sanctionTarget(f_context, sanction::shaken, "That player is already shaken!", "Shook player.", "A moderator has shaken your words!");
}

void cmdUnShake(CommandContext &f_context)
{
    unsanctionTarget(f_context, sanction::shaken, "That player is not shaken!", "Unshook player.", "A moderator has unshook you!");
}

void cmdMedieval(CommandContext &f_context)
{
    if (auto l_target = f_context.resolveTarget()) {
        const bool l_was_sanctioned = l_target->hasSanction(sanction::medieval);
        if (!applySanction(f_context, *l_target, sanction::medieval))
            return;
        if (l_was_sanctioned)
            f_context.reply("That player is already speaking Ye Olde English!");
        else {
            f_context.reply("It is done, sire.");
            l_target->reply("Forsooth! Thine speech will henceforth be Ye Olde!");
        }
    }
}

void cmdUnmedieval(CommandContext &f_context)
{
    if (auto l_target = f_context.resolveTarget()) {
        const bool l_was_sanctioned = l_target->hasSanction(sanction::medieval);
        liftSanction(f_context, *l_target, sanction::medieval);
        if (!l_was_sanctioned)
            f_context.reply("That player is not speaking Ye Olde English!");
        else {
            f_context.reply("Un-medieval'd player.");
            l_target->reply("Hark! Thine speech hast been returneth to normal.");
        }
    }
}

void cmdMedievalMode(CommandContext &f_context)
{
    akashi::Area *l_area = f_context.area();
    l_area->toggleMedievalMode();
    const QString l_state = l_area->isMedievalMode() ? "enabled." : "disabled.";
    f_context.replyToArea("Hear ye, hear ye! Medieval Mode is now " + l_state);
}

void cmdMutePM(CommandContext &f_context)
{
    akashi::ClientSession *l_self = f_context.server()->clientById(f_context.clientId());
    l_self->setPmMuted(!l_self->isPmMuted());
    QString l_str_en = l_self->isPmMuted() ? "muted" : "unmuted";
    f_context.reply("PM's are now " + l_str_en);
}

void cmdToggleAdverts(CommandContext &f_context)
{
    akashi::ClientSession *l_self = f_context.server()->clientById(f_context.clientId());
    l_self->setAdvertEnabled(!l_self->isAdvertEnabled());
    QString l_str_en = l_self->isAdvertEnabled() ? "on" : "off";
    f_context.reply("Advertisements turned " + l_str_en);
}

void cmdAfk(CommandContext &f_context)
{
    akashi::ClientSession *l_self = f_context.server()->clientById(f_context.clientId());
    l_self->setAfk(true);
    f_context.reply("You are now AFK.");
    l_self->setCharacterName(l_self->characterName() + " [AFK]");
}

void cmdCharCurse(CommandContext &f_context)
{
    akashi::ClientSession *l_target = targetClient(f_context);
    if (l_target == nullptr) {
        return;
    }

    if (l_target->isCharCursed()) {
        f_context.reply("That player is already charcursed!");
        return;
    }

    // The same administration-time staff protection every sanction
    // command applies.
    if (l_target->canPerform(akashi::permission::sanction_immune) && !f_context.canPerform(akashi::permission::super)) {
        f_context.reply("That player is protected from sanctions.");
        return;
    }

    QStringList l_char_names;
    if (f_context.argc() == 1) {
        l_char_names << l_target->character();
    }
    else {
        QStringList l_argv = f_context.arguments();
        l_argv.removeFirst();
        l_char_names = l_argv.join(" ").split(",");
        for (const QString &l_char_name : std::as_const(l_char_names)) {
            if (f_context.server()->characterId(l_char_name) == -1) {
                f_context.reply("Could not find character: " + l_char_name);
                return;
            }
        }
    }

    // The name list travels as the stored payload, so the curse comes
    // back with its list on reconnect.
    const QString l_moderator = f_context.server()->authType() == AuthType::ADVANCED
                                    ? f_context.moderatorName()
                                    : QStringLiteral("moderator");
    akashi::ClientSession *l_issuer = f_context.server()->clientById(f_context.clientId());
    const QList<akashi::ClientSession *> l_affected = f_context.server()->applySanction(
        l_target->ipid(), l_target->hwid(), sanction::charcurse, l_moderator, std::nullopt, l_char_names.join(","),
        l_issuer == l_target ? nullptr : l_issuer);

    // The refresh shows each cursed window its narrowed character list; a
    // window caught outside the list goes back to the select screen.
    for (akashi::ClientSession *l_session : l_affected) {
        f_context.server()->updateCharsTaken(f_context.server()->areaById(l_session->areaId()));
        if (!l_session->charCurseList().contains(f_context.server()->characterId(l_session->character()))) {
            l_session->takeCharacter(-1, true);
        }
    }

    l_target->sendServerMessage("You have been charcursed!");
    f_context.reply("Charcursed player.");
}

void cmdUnCharCurse(CommandContext &f_context)
{
    akashi::ClientSession *l_target = targetClient(f_context);
    if (l_target == nullptr) {
        return;
    }

    if (!l_target->isCharCursed()) {
        f_context.reply("That player is not charcursed!");
        return;
    }
    const QList<akashi::ClientSession *> l_affected = f_context.server()->removeSanction(l_target->ipid(), sanction::charcurse);
    for (akashi::ClientSession *l_session : l_affected) {
        f_context.server()->updateCharsTaken(f_context.server()->areaById(l_session->areaId()));
    }
    f_context.reply("Uncharcursed player.");
    l_target->sendServerMessage("You were uncharcursed.");
}

void cmdCharSelect(CommandContext &f_context)
{
    akashi::ClientSession *l_self = f_context.server()->clientById(f_context.clientId());
    l_self->takeCharacter(-1, true);
}

void cmdForceCharSelect(CommandContext &f_context)
{
    if (auto l_target = f_context.resolveTarget()) {
        l_target->forceCharacterSelect();
        f_context.reply("Client has been forced into character select!");
    }
}

void cmdA(CommandContext &f_context)
{
    bool ok;
    int l_area_id = f_context.argument(0).toInt(&ok);
    if (!ok) {
        f_context.reply("This does not look like a valid AreaID.");
        return;
    }
    // areaById() returns nullptr for any id outside the range, so an
    // out-of-range (or negative) id would crash on the owners() call below.
    if (l_area_id < 0 || l_area_id >= f_context.server()->areaCount()) {
        f_context.reply("This does not look like a valid AreaID.");
        return;
    }

    akashi::Area *l_area = f_context.server()->areaById(l_area_id);
    if (!l_area->owners().contains(f_context.clientId())) {
        f_context.reply("You are not CM in that area.");
        return;
    }

    QStringList l_argv = f_context.arguments();
    l_argv.removeAt(0);
    QString l_sender_name = f_context.name();
    QString l_ooc_message = l_argv.join(" ");
    f_context.server()->broadcast(ao2::ChatToClient{.name = "[CM]" + l_sender_name, .message = l_ooc_message}.write(), l_area_id);
    announceGlobalMessage(f_context, QStringLiteral("cm"), l_ooc_message);
}

void cmdS(CommandContext &f_context)
{
    int l_all_areas = f_context.server()->areaCount() - 1;
    QString l_sender_name = f_context.name();
    QString l_ooc_message = f_context.arguments().join(" ");

    for (int i = 0; i <= l_all_areas; i++) {
        if (f_context.server()->areaById(i)->owners().contains(f_context.clientId()))
            f_context.server()->broadcast(ao2::ChatToClient{.name = "[CM]" + l_sender_name, .message = l_ooc_message}.write(), i);
    }
    announceGlobalMessage(f_context, QStringLiteral("cm"), l_ooc_message);
}

void cmdFirstPerson(CommandContext &f_context)
{
    akashi::ClientSession *l_self = f_context.server()->clientById(f_context.clientId());
    l_self->setFirstPerson(!l_self->isFirstPerson());
    QString l_str_en = l_self->isFirstPerson() ? "enabled" : "disabled";
    f_context.reply("First person mode " + l_str_en + ".");
}

void registerMessagingCommands(CommandService &f_registry)
{
    f_registry.registerCommand(
        {.name = QStringLiteral("pos"), .permissions = {permission::characters_pos}, .description = QStringLiteral("Moves you to a position in the area (def, pro, wit, jud, ...)."), .arguments = {Argument::text("position")}},
        cmdPos, QStringLiteral("core"));
    f_registry.registerCommand(
        {.name = QStringLiteral("forcepos"), .permissions = {permission::cm_forcepos}, .description = QStringLiteral("Forces a client to a position."), .arguments = {Argument::text("position"), Argument::text("id").meaning("the ID of a player, or * for everyone in the area")}},
        cmdForcePos, QStringLiteral("core"));
    f_registry.registerCommand(
        {.name = QStringLiteral("g"), .permissions = {permission::messaging_g}, .description = QStringLiteral("Sends a message to the global chat."), .arguments = {Argument::rest("message")}},
        cmdG, QStringLiteral("core"));
    f_registry.registerCommand(
        {.name = QStringLiteral("need"), .permissions = {permission::messaging_need}, .description = QStringLiteral("Sends a player advert to everyone with adverts enabled."), .arguments = {Argument::rest("message")}},
        cmdNeed, QStringLiteral("core"));
    f_registry.registerCommand(
        {.name = QStringLiteral("switch"), .permissions = {permission::characters_switch}, .description = QStringLiteral("Switches you to the named character."), .arguments = {Argument::rest("character")}},
        cmdSwitch, QStringLiteral("core"));
    f_registry.registerCommand(
        {.name = QStringLiteral("randomchar"), .permissions = {permission::characters_randomchar}, .description = QStringLiteral("Picks a random character for you.")},
        cmdRandomChar, QStringLiteral("core"));
    f_registry.registerCommand(
        {.name = QStringLiteral("toggleglobal"), .permissions = {permission::messaging_toggleglobal}, .description = QStringLiteral("Toggles whether you receive global chat.")},
        cmdToggleGlobal, QStringLiteral("core"));
    f_registry.registerCommand(
        {.name = QStringLiteral("pm"), .permissions = {permission::messaging_pm}, .description = QStringLiteral("Sends a private message to a client."), .arguments = {Argument::of("player", "id"), Argument::rest("message")}},
        cmdPM, QStringLiteral("core"));
    f_registry.registerCommand(
        {.name = QStringLiteral("announce"), .permissions = {permission::announcer}, .description = QStringLiteral("Sends an announcement to the whole server."), .arguments = {Argument::rest("message")}},
        cmdAnnounce, QStringLiteral("core"));
    f_registry.registerCommand(
        {.name = QStringLiteral("m"), .permissions = {permission::chat_moderator}, .description = QStringLiteral("Sends a message to the moderator chat."), .arguments = {Argument::rest("message")}},
        cmdM, QStringLiteral("core"));
    f_registry.registerCommand(
        {.name = QStringLiteral("gm"), .permissions = {permission::chat_moderator}, .description = QStringLiteral("Sends a global message tagged as a moderator."), .arguments = {Argument::rest("message")}},
        cmdGM, QStringLiteral("core"));
    f_registry.registerCommand(
        {.name = QStringLiteral("lm"), .permissions = {permission::chat_moderator}, .description = QStringLiteral("Sends an area message tagged as a moderator."), .arguments = {Argument::rest("message")}},
        cmdLM, QStringLiteral("core"));
    f_registry.registerCommand(
        {.name = QStringLiteral("gimp"), .permissions = {permission::sanction_gimp}, .description = QStringLiteral("Replaces a client's IC messages with canned lines, until a time like 1d12h if one is given."), .arguments = {Argument::of("player", "id"), Argument::of("until", "until").toTheEnd().orNothing()}},
        cmdGimp, QStringLiteral("core"));
    f_registry.registerCommand(
        {.name = QStringLiteral("ungimp"), .permissions = {permission::sanction_gimp}, .description = QStringLiteral("Lifts a client's gimp."), .arguments = {Argument::of("player", "id")}},
        cmdUngimp, QStringLiteral("core"));
    f_registry.registerCommand(
        {.name = QStringLiteral("disemvowel"), .permissions = {permission::sanction_disemvowel}, .description = QStringLiteral("Strips the vowels from a client's IC messages, until a time like 1d12h if one is given."), .arguments = {Argument::of("player", "id"), Argument::of("until", "until").toTheEnd().orNothing()}},
        cmdDisemvowel, QStringLiteral("core"));
    f_registry.registerCommand(
        {.name = QStringLiteral("undisemvowel"), .permissions = {permission::sanction_disemvowel}, .description = QStringLiteral("Gives a client their vowels back."), .arguments = {Argument::of("player", "id")}},
        cmdUnDisemvowel, QStringLiteral("core"));
    f_registry.registerCommand(
        {.name = QStringLiteral("shake"), .permissions = {permission::sanction_shake}, .description = QStringLiteral("Shuffles the words of a client's IC messages, until a time like 1d12h if one is given."), .arguments = {Argument::of("player", "id"), Argument::of("until", "until").toTheEnd().orNothing()}},
        cmdShake, QStringLiteral("core"));
    f_registry.registerCommand(
        {.name = QStringLiteral("unshake"), .permissions = {permission::sanction_shake}, .description = QStringLiteral("Stops shuffling a client's IC messages."), .arguments = {Argument::of("player", "id")}},
        cmdUnShake, QStringLiteral("core"));
    f_registry.registerCommand(
        {.name = QStringLiteral("medieval"), .permissions = {permission::sanction_medieval}, .description = QStringLiteral("Makes a client speak in medieval English, until a time like 1d12h if one is given."), .arguments = {Argument::of("player", "id"), Argument::of("until", "until").toTheEnd().orNothing()}},
        cmdMedieval, QStringLiteral("core"));
    f_registry.registerCommand(
        {.name = QStringLiteral("unmedieval"), .permissions = {permission::sanction_medieval}, .description = QStringLiteral("Returns a client to plain speech."), .arguments = {Argument::of("player", "id")}},
        cmdUnmedieval, QStringLiteral("core"));
    f_registry.registerCommand(
        {.name = QStringLiteral("medievalmode"), .aliases = {"medieval_mode"}, .permissions = {permission::sanction_medieval}, .description = QStringLiteral("Toggles medieval mode in the area.")},
        cmdMedievalMode, QStringLiteral("core"));
    f_registry.registerCommand(
        {.name = QStringLiteral("mutepm"), .permissions = {permission::messaging_mutepm}, .description = QStringLiteral("Toggles whether you receive private messages.")},
        cmdMutePM, QStringLiteral("core"));
    f_registry.registerCommand(
        {.name = QStringLiteral("toggleadverts"), .permissions = {permission::messaging_toggleadverts}, .description = QStringLiteral("Toggles whether you receive player adverts.")},
        cmdToggleAdverts, QStringLiteral("core"));
    f_registry.registerCommand(
        {.name = QStringLiteral("afk"), .permissions = {permission::messaging_afk}, .description = QStringLiteral("Marks you as away.")},
        cmdAfk, QStringLiteral("core"));
    f_registry.registerCommand(
        {.name = QStringLiteral("charcurse"), .permissions = {permission::sanction_charcurse}, .description = QStringLiteral("Restricts a client to the listed characters."), .arguments = {Argument::of("player", "id"), Argument::rest("characters").orNothing().meaning("names with commas between them")}},
        cmdCharCurse, QStringLiteral("core"));
    f_registry.registerCommand(
        {.name = QStringLiteral("uncharcurse"), .permissions = {permission::sanction_charcurse}, .description = QStringLiteral("Lifts a client's character restriction."), .arguments = {Argument::of("player", "id")}},
        cmdUnCharCurse, QStringLiteral("core"));
    f_registry.registerCommand(
        {.name = QStringLiteral("charselect"), .permissions = {permission::characters_charselect}, .description = QStringLiteral("Returns you to character select.")},
        cmdCharSelect, QStringLiteral("core"));
    f_registry.registerCommand(
        {.name = QStringLiteral("force_charselect"), .aliases = {"forcecharselect"}, .permissions = {permission::force_charselect}, .description = QStringLiteral("Forces a client back to character select."), .arguments = {Argument::of("player", "id")}},
        cmdForceCharSelect, QStringLiteral("core"));
    f_registry.registerCommand(
        {.name = QStringLiteral("a"), .permissions = {permission::messaging_a}, .description = QStringLiteral("Sends a message to an area you own."), .arguments = {Argument::number("area").atLeast(0), Argument::rest("message")}},
        cmdA, QStringLiteral("core"));
    f_registry.registerCommand({"s", {}, {permission::messaging_s}, 0, "/s <message>", "Sends a message to every area you own."}, cmdS, "core");
    f_registry.registerCommand(
        {.name = QStringLiteral("firstperson"), .permissions = {permission::messaging_firstperson}, .description = QStringLiteral("Toggles first-person mode; your emotes stay hidden from others.")},
        cmdFirstPerson, QStringLiteral("core"));
}

} // namespace akashi::commands
