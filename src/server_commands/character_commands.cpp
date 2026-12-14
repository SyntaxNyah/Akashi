#include "server_commands/character_commands.h"

#include "akashi/command_context.h"
#include "akashi/command_spec.h"
#include "akashi/permissions.h"
#include "commands/command_registry.h"
#include "core/actions/character_actions.h"
#include "core/character_list.h"
#include "core/client_identity.h"
#include "core/client_person.h"
#include "core/player_directory.h"
#include "packets/text_utils.h"
#include "server_commands/command_helpers.h"
#include "shared/random.h"
#include "world/area.h"

#include <functional>

namespace akashi::commands {

CharacterCommands::CharacterCommands(CharacterActions &f_character_actions, const PlayerDirectory &f_players, const CharacterList &f_characters) :
    m_character_actions(f_character_actions),
    m_players(f_players),
    m_characters(f_characters)
{}

void CharacterCommands::cmdPos(CommandContext &f_context)
{
    m_character_actions.changePosition(f_context.identity(), f_context.argument(0));
}

void CharacterCommands::cmdForcePos(CommandContext &f_context)
{
    QList<ClientIdentity *> l_targets;
    int l_forced_clients = 0;
    if (f_context.argument(1) != "*") {
        const auto l_target = f_context.resolveTarget(1);
        if (!l_target) {
            return;
        }
        l_targets.append(m_players.identityById(l_target->identityId()));
    }
    else {
        const QList<ClientIdentity *> l_identities = m_players.identities();
        for (ClientIdentity *l_identity : l_identities) {
            if (l_identity->areaId() == f_context.areaId())
                l_targets.append(l_identity);
        }
    }
    for (ClientIdentity *l_target : l_targets) {
        l_target->sendServerMessage("Position forcibly changed by CM.");
        m_character_actions.changePosition(*l_target, f_context.argument(0));
        l_forced_clients++;
    }
    // The summary echoes what was actually stored, not the raw argument.
    f_context.reply("Forced " + QString::number(l_forced_clients) + " into pos " + akashi::sanitizePosition(f_context.argument(0)) + ".");
}

Outcome CharacterCommands::changeCharacter(CommandContext &f_context, const ClientIdentity &f_identity, const CharacterChange &f_change)
{
    return m_character_actions.change(f_identity.actor(), f_identity.areaId(), f_change);
}

void CharacterCommands::cmdSwitch(CommandContext &f_context)
{
    int l_selected_char_id = m_characters.idOf(f_context.arguments().join(" "));
    if (l_selected_char_id == -1) {
        f_context.reply("That does not look like a valid character.");
        return;
    }
    const Outcome l_outcome = changeCharacter(f_context, f_context.identity(), {l_selected_char_id});
    if (!l_outcome.is_done) {
        f_context.reply(l_outcome.text.isEmpty() ? QStringLiteral("The character you picked is either taken or invalid.") : l_outcome.text);
    }
}

void CharacterCommands::cmdRandomChar(CommandContext &f_context)
{
    akashi::Area *l_area = f_context.area();

    // Collect the free characters in one pass. The old retry loop drew random
    // ids until one was free, which never terminated once every character was
    // taken - one command could hang the whole single-threaded server.
    const QList<int> l_taken = l_area->charactersTaken();
    QList<int> l_free;
    const int l_count = m_characters.count();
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

static void cmdAfk(CommandContext &f_context)
{
    f_context.identity().person().setAfk(true);
    f_context.reply("You are now AFK.");
}

void CharacterCommands::cmdCharSelect(CommandContext &f_context)
{
    replyWith(f_context, changeCharacter(f_context, f_context.identity(), {-1, true}));
}

static void cmdForceCharSelect(CommandContext &f_context)
{
    if (auto l_target = f_context.resolveTarget()) {
        l_target->forceCharacterSelect();
        f_context.reply("Client has been forced into character select!");
    }
}

static void cmdFirstPerson(CommandContext &f_context)
{
    ClientIdentity &l_self = f_context.identity();
    l_self.first_person = !l_self.first_person;
    QString l_str_en = l_self.first_person ? "enabled" : "disabled";
    f_context.reply("First person mode " + l_str_en + ".");
}

void CharacterCommands::registerIn(CommandRegistry &f_registry)
{
    f_registry.registerCommand(
        {.name = QStringLiteral("pos"), .permissions = {permission::characters_pos}, .description = QStringLiteral("Moves you to a position in the area (def, pro, wit, jud, ...)."), .arguments = {Argument::text("position").from("position")}},
        std::bind_front(&CharacterCommands::cmdPos, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("forcepos"), .permissions = {permission::cm_forcepos}, .description = QStringLiteral("Forces a client to a position."), .arguments = {Argument::text("position").from("position"), Argument::text("id").from("person").suggesting({"*"}).meaning("a person, or * for everyone in the area")}},
        std::bind_front(&CharacterCommands::cmdForcePos, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("switch"), .permissions = {permission::characters_switch}, .description = QStringLiteral("Switches you to the named character."), .arguments = {Argument::rest("character").from("character")}},
        std::bind_front(&CharacterCommands::cmdSwitch, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("randomchar"), .permissions = {permission::characters_randomchar}, .description = QStringLiteral("Picks a random character for you.")},
        std::bind_front(&CharacterCommands::cmdRandomChar, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("afk"), .permissions = {permission::messaging_afk}, .description = QStringLiteral("Marks you as away.")},
        cmdAfk, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("charselect"), .permissions = {permission::characters_charselect}, .description = QStringLiteral("Returns you to character select.")},
        std::bind_front(&CharacterCommands::cmdCharSelect, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("force_charselect"), .aliases = {"forcecharselect"}, .permissions = {permission::force_charselect}, .description = QStringLiteral("Forces a client back to character select."), .arguments = {Argument::of("person", "person")}},
        cmdForceCharSelect, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("firstperson"), .permissions = {permission::messaging_firstperson}, .description = QStringLiteral("Toggles first-person mode; your emotes stay hidden from others.")},
        cmdFirstPerson, QStringLiteral("core"));
}

} // namespace akashi::commands
