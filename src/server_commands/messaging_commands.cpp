#include "server_commands/messaging_commands.h"

#include "akashi/command_context.h"
#include "akashi/command_spec.h"
#include "akashi/event.h"
#include "akashi/permissions.h"
#include "akashi/sanctions.h"
#include "commands/command_registry.h"
#include "core/actions/character_actions.h"
#include "core/actions/ooc_chat_actions.h"
#include "core/broadcaster.h"
#include "core/character_list.h"
#include "core/client_identity.h"
#include "core/client_person.h"
#include "core/moderation_service.h"
#include "core/player_directory.h"
#include "core/server_parts.h"
#include "core/server_settings.h"
#include "packets/text_utils.h"
#include "protocol/ao2/chat.h"
#include "protocol/packet.h"
#include "server_commands/moderation_commands.h"
#include "shared/random.h"
#include "world/area.h"
#include "world/world.h"

#include <optional>
#include <utility>

namespace akashi::commands {

static void say(CommandContext &f_context, const OocMessage &f_message, int f_area_id)
{
    const Actor l_actor = f_context.identity().actor();
    const Outcome l_outcome = f_context.parts().ooc_chat_actions->say(l_actor, f_area_id, f_message);
    if (!l_outcome.text.isEmpty()) {
        f_context.reply(l_outcome.text);
    }
}

static void say(CommandContext &f_context, ooc::Channel f_channel)
{
    say(f_context, {.message = f_context.arguments().join(" "), .channel = f_channel}, f_context.areaId());
}

void cmdPos(CommandContext &f_context)
{
    f_context.parts().character_actions->changePosition(f_context.identity(), f_context.argument(0));
}

void cmdForcePos(CommandContext &f_context)
{
    QList<ClientIdentity *> l_targets;
    int l_forced_clients = 0;
    if (f_context.argument(1) != "*") {
        const auto l_target = f_context.resolveTarget(1);
        if (!l_target) {
            return;
        }
        l_targets.append(f_context.parts().players->identityById(l_target->identityId()));
    }
    else {
        const QList<ClientIdentity *> l_identities = f_context.parts().players->identities();
        for (ClientIdentity *l_identity : l_identities) {
            if (l_identity->areaId() == f_context.areaId())
                l_targets.append(l_identity);
        }
    }
    for (ClientIdentity *l_target : l_targets) {
        l_target->sendServerMessage("Position forcibly changed by CM.");
        f_context.parts().character_actions->changePosition(*l_target, f_context.argument(0));
        l_forced_clients++;
    }
    // The summary echoes what was actually stored, not the raw argument.
    f_context.reply("Forced " + QString::number(l_forced_clients) + " into pos " + akashi::sanitizePosition(f_context.argument(0)) + ".");
}

void cmdG(CommandContext &f_context)
{
    say(f_context, ooc::Channel::Global);
}

void cmdNeed(CommandContext &f_context)
{
    say(f_context, ooc::Channel::Advert);
}

static Outcome changeCharacter(CommandContext &f_context, const ClientIdentity &f_identity, const CharacterChange &f_change)
{
    return f_context.parts().character_actions->change(f_identity.actor(), f_identity.areaId(), f_change);
}

void cmdSwitch(CommandContext &f_context)
{
    int l_selected_char_id = f_context.parts().characters->idOf(f_context.arguments().join(" "));
    if (l_selected_char_id == -1) {
        f_context.reply("That does not look like a valid character.");
        return;
    }
    const Outcome l_outcome = changeCharacter(f_context, f_context.identity(), {l_selected_char_id});
    if (!l_outcome.is_done) {
        f_context.reply(l_outcome.text.isEmpty() ? QStringLiteral("The character you picked is either taken or invalid.") : l_outcome.text);
    }
}

void cmdRandomChar(CommandContext &f_context)
{
    akashi::Area *l_area = f_context.area();

    // Collect the free characters in one pass. The old retry loop drew random
    // ids until one was free, which never terminated once every character was
    // taken - one command could hang the whole single-threaded server.
    const QList<int> l_taken = l_area->charactersTaken();
    QList<int> l_free;
    const int l_count = f_context.parts().characters->count();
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
    replyWith(f_context, changeCharacter(f_context, f_context.identity(), {l_selected_char_id}));
}

void cmdToggleGlobal(CommandContext &f_context)
{
    ClientPerson &l_self = f_context.identity().person();
    l_self.is_global_enabled = !l_self.is_global_enabled;
    QString l_str_en = l_self.is_global_enabled ? "shown" : "hidden";
    f_context.reply("Global chat set to " + l_str_en);
}

void cmdPM(CommandContext &f_context)
{
    if (const auto l_target = f_context.resolveTarget()) {
        say(f_context, {.message = f_context.arguments().mid(1).join(" "), .channel = ooc::Channel::Pm, .to = l_target->identityId()}, f_context.areaId());
    }
}

void cmdAnnounce(CommandContext &f_context)
{
    f_context.replyToServer("=== Announcement ===\r\n" + f_context.arguments().join(" ") + "\r\n=============");
}

void cmdM(CommandContext &f_context)
{
    say(f_context, ooc::Channel::Moderators);
}

void cmdGM(CommandContext &f_context)
{
    say(f_context, ooc::Channel::GlobalModerator);
}

void cmdLM(CommandContext &f_context)
{
    say(f_context, ooc::Channel::AreaModerator);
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
    if (sanctionWithoutPlayer(f_context, sanction::medieval, false)) {
        return;
    }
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
    if (sanctionWithoutPlayer(f_context, sanction::medieval, true)) {
        return;
    }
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
    toggleSetting(f_context, "medieval_mode");
}

void cmdMutePM(CommandContext &f_context)
{
    ClientPerson &l_self = f_context.identity().person();
    l_self.is_pm_muted = !l_self.is_pm_muted;
    QString l_str_en = l_self.is_pm_muted ? "muted" : "unmuted";
    f_context.reply("PM's are now " + l_str_en);
}

void cmdToggleAdverts(CommandContext &f_context)
{
    ClientPerson &l_self = f_context.identity().person();
    l_self.is_advert_enabled = !l_self.is_advert_enabled;
    QString l_str_en = l_self.is_advert_enabled ? "on" : "off";
    f_context.reply("Advertisements turned " + l_str_en);
}

void cmdAfk(CommandContext &f_context)
{
    f_context.identity().person().setAfk(true);
    f_context.reply("You are now AFK.");
}

void cmdCharCurse(CommandContext &f_context)
{
    ClientPerson *l_target = targetClient(f_context);
    if (l_target == nullptr) {
        return;
    }

    if (l_target->hasSanction(sanction::charcurse)) {
        f_context.reply("That player is already charcursed!");
        return;
    }

    // The same administration-time staff protection every sanction
    // command applies.
    if (l_target->active_identity->canPerform(akashi::permission::sanction_immune) && !f_context.canPerform(akashi::permission::super)) {
        f_context.reply("That player is protected from sanctions.");
        return;
    }

    QStringList l_char_names;
    if (f_context.argc() == 1) {
        l_char_names << l_target->active_identity->character();
    }
    else {
        QStringList l_argv = f_context.arguments();
        l_argv.removeFirst();
        l_char_names = l_argv.join(" ").split(",");
        for (const QString &l_char_name : std::as_const(l_char_names)) {
            if (f_context.parts().characters->idOf(l_char_name) == -1) {
                f_context.reply("Could not find character: " + l_char_name);
                return;
            }
        }
    }

    // The name list travels as the stored payload, so the curse comes
    // back with its list on reconnect.
    const QString l_moderator = f_context.parts().settings->authType() == AuthType::ADVANCED
                                    ? f_context.moderatorName()
                                    : QStringLiteral("moderator");
    ClientPerson *l_issuer = &f_context.identity().person();
    const QList<ClientPerson *> l_affected = f_context.parts().moderation->applySanction(
        l_target->ipid, l_target->hwid, sanction::charcurse, l_moderator, std::nullopt, l_char_names.join(","),
        l_issuer == l_target ? nullptr : l_issuer);

    // The refresh shows each cursed window its narrowed character list; a
    // window caught outside the list goes back to the select screen.
    for (ClientPerson *l_client : l_affected) {
        for (ClientIdentity *l_identity : std::as_const(l_client->identities)) {
            f_context.parts().broadcaster->takenCharacters(*l_identity->area());
            if (!l_client->mayPlay(f_context.parts().characters->idOf(l_identity->character()))) {
                changeCharacter(f_context, *l_identity, {-1, true});
            }
        }
    }

    l_target->active_identity->sendServerMessage("You have been charcursed!");
    f_context.reply("Charcursed player.");
}

void cmdUnCharCurse(CommandContext &f_context)
{
    ClientPerson *l_target = targetClient(f_context);
    if (l_target == nullptr) {
        return;
    }

    if (!l_target->hasSanction(sanction::charcurse)) {
        f_context.reply("That player is not charcursed!");
        return;
    }
    const QList<ClientPerson *> l_affected = f_context.parts().moderation->removeSanction(l_target->ipid, sanction::charcurse);
    for (ClientPerson *l_client : l_affected) {
        for (const ClientIdentity *l_identity : std::as_const(l_client->identities)) {
            f_context.parts().broadcaster->takenCharacters(*l_identity->area());
        }
    }
    f_context.reply("Uncharcursed player.");
    l_target->active_identity->sendServerMessage("You were uncharcursed.");
}

void cmdCharSelect(CommandContext &f_context)
{
    replyWith(f_context, changeCharacter(f_context, f_context.identity(), {-1, true}));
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
    if (l_area_id < 0 || l_area_id >= f_context.parts().world->areaCount()) {
        f_context.reply("This does not look like a valid AreaID.");
        return;
    }

    say(f_context, {.message = f_context.arguments().mid(1).join(" "), .channel = ooc::Channel::Cm}, l_area_id);
}

void cmdS(CommandContext &f_context)
{
    say(f_context, ooc::Channel::OwnedAreas);
}

void cmdFirstPerson(CommandContext &f_context)
{
    ClientIdentity &l_self = f_context.identity();
    l_self.first_person = !l_self.first_person;
    QString l_str_en = l_self.first_person ? "enabled" : "disabled";
    f_context.reply("First person mode " + l_str_en + ".");
}

void registerMessagingCommands(CommandRegistry &f_registry)
{
    f_registry.registerCommand(
        {.name = QStringLiteral("pos"), .permissions = {permission::characters_pos}, .description = QStringLiteral("Moves you to a position in the area (def, pro, wit, jud, ...)."), .arguments = {Argument::text("position")}},
        cmdPos, QStringLiteral("core"));
    f_registry.registerCommand(
        {.name = QStringLiteral("forcepos"), .permissions = {permission::cm_forcepos}, .description = QStringLiteral("Forces a client to a position."), .arguments = {Argument::text("position"), Argument::text("id").meaning("a person, or * for everyone in the area")}},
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
        {.name = QStringLiteral("pm"), .permissions = {permission::messaging_pm}, .description = QStringLiteral("Sends a private message to a client."), .arguments = {Argument::of("person", "person"), Argument::rest("message")}},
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
        {.name = QStringLiteral("gimp"), .permissions = {permission::sanction_gimp}, .description = QStringLiteral("Replaces a client's IC messages with canned lines, until a time like 1d12h if one is given."), .arguments = {Argument::of("person", "person"), Argument::of("until", "until").toTheEnd().orNothing()}},
        cmdGimp, QStringLiteral("core"));
    f_registry.registerCommand(
        {.name = QStringLiteral("ungimp"), .permissions = {permission::sanction_gimp}, .description = QStringLiteral("Lifts a client's gimp."), .arguments = {Argument::of("person", "person")}},
        cmdUngimp, QStringLiteral("core"));
    f_registry.registerCommand(
        {.name = QStringLiteral("disemvowel"), .permissions = {permission::sanction_disemvowel}, .description = QStringLiteral("Strips the vowels from a client's IC messages, until a time like 1d12h if one is given."), .arguments = {Argument::of("person", "person"), Argument::of("until", "until").toTheEnd().orNothing()}},
        cmdDisemvowel, QStringLiteral("core"));
    f_registry.registerCommand(
        {.name = QStringLiteral("undisemvowel"), .permissions = {permission::sanction_disemvowel}, .description = QStringLiteral("Gives a client their vowels back."), .arguments = {Argument::of("person", "person")}},
        cmdUnDisemvowel, QStringLiteral("core"));
    f_registry.registerCommand(
        {.name = QStringLiteral("shake"), .permissions = {permission::sanction_shake}, .description = QStringLiteral("Shuffles the words of a client's IC messages, until a time like 1d12h if one is given."), .arguments = {Argument::of("person", "person"), Argument::of("until", "until").toTheEnd().orNothing()}},
        cmdShake, QStringLiteral("core"));
    f_registry.registerCommand(
        {.name = QStringLiteral("unshake"), .permissions = {permission::sanction_shake}, .description = QStringLiteral("Stops shuffling a client's IC messages."), .arguments = {Argument::of("person", "person")}},
        cmdUnShake, QStringLiteral("core"));
    f_registry.registerCommand(
        {.name = QStringLiteral("medieval"), .permissions = {permission::sanction_medieval}, .description = QStringLiteral("Makes a client speak in medieval English, until a time like 1d12h if one is given."), .arguments = {Argument::of("person", "person"), Argument::of("until", "until").toTheEnd().orNothing()}},
        cmdMedieval, QStringLiteral("core"));
    f_registry.registerCommand(
        {.name = QStringLiteral("unmedieval"), .permissions = {permission::sanction_medieval}, .description = QStringLiteral("Returns a client to plain speech."), .arguments = {Argument::of("person", "person")}},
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
        {.name = QStringLiteral("charcurse"), .permissions = {permission::sanction_charcurse}, .description = QStringLiteral("Restricts a client to the listed characters."), .arguments = {Argument::of("person", "person"), Argument::rest("characters").orNothing().meaning("names with commas between them")}},
        cmdCharCurse, QStringLiteral("core"));
    f_registry.registerCommand(
        {.name = QStringLiteral("uncharcurse"), .permissions = {permission::sanction_charcurse}, .description = QStringLiteral("Lifts a client's character restriction."), .arguments = {Argument::of("person", "person")}},
        cmdUnCharCurse, QStringLiteral("core"));
    f_registry.registerCommand(
        {.name = QStringLiteral("charselect"), .permissions = {permission::characters_charselect}, .description = QStringLiteral("Returns you to character select.")},
        cmdCharSelect, QStringLiteral("core"));
    f_registry.registerCommand(
        {.name = QStringLiteral("force_charselect"), .aliases = {"forcecharselect"}, .permissions = {permission::force_charselect}, .description = QStringLiteral("Forces a client back to character select."), .arguments = {Argument::of("person", "person")}},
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
