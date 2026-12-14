#include "server_commands/charcurse_commands.h"

#include "akashi/command_context.h"
#include "akashi/command_spec.h"
#include "akashi/permissions.h"
#include "akashi/sanctions.h"
#include "commands/command_registry.h"
#include "core/actions/character_actions.h"
#include "core/broadcaster.h"
#include "core/character_list.h"
#include "core/client_identity.h"
#include "core/client_person.h"
#include "core/moderation_service.h"
#include "core/server_settings.h"
#include "server_commands/command_helpers.h"
#include "world/area.h"

#include <functional>
#include <optional>
#include <utility>

namespace akashi::commands {

CharcurseCommands::CharcurseCommands(CharacterActions &f_character_actions, const ServerSettings &f_settings, const Broadcaster &f_broadcaster, const CharacterList &f_characters, CoreModerationService &f_moderation) :
    m_character_actions(f_character_actions),
    m_settings(f_settings),
    m_broadcaster(f_broadcaster),
    m_characters(f_characters),
    m_moderation(f_moderation)
{}

Outcome CharcurseCommands::changeCharacter(CommandContext &f_context, const ClientIdentity &f_identity, const CharacterChange &f_change)
{
    return m_character_actions.change(f_identity.actor(), f_identity.areaId(), f_change);
}

void CharcurseCommands::cmdCharCurse(CommandContext &f_context)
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
            if (m_characters.idOf(l_char_name) == -1) {
                f_context.reply("Could not find character: " + l_char_name);
                return;
            }
        }
    }

    // The name list travels as the stored payload, so the curse comes
    // back with its list on reconnect.
    const QString l_moderator = m_settings.authType() == AuthType::ADVANCED
                                    ? f_context.moderatorName()
                                    : QStringLiteral("moderator");
    ClientPerson *l_issuer = &f_context.identity().person();
    const QList<ClientPerson *> l_affected = m_moderation.applySanction(
        l_target->ipid, l_target->hwid, sanction::charcurse, l_moderator, std::nullopt, l_char_names.join(","),
        l_issuer == l_target ? nullptr : l_issuer);

    // The refresh shows each cursed window its narrowed character list; a
    // window caught outside the list goes back to the select screen.
    for (ClientPerson *l_client : l_affected) {
        for (ClientIdentity *l_identity : std::as_const(l_client->identities)) {
            m_broadcaster.takenCharacters(*l_identity->area());
            if (!l_client->mayPlay(m_characters.idOf(l_identity->character()))) {
                changeCharacter(f_context, *l_identity, {-1, true});
            }
        }
    }

    l_target->active_identity->sendServerMessage("You have been charcursed!");
    f_context.reply("Charcursed player.");
}

void CharcurseCommands::cmdUnCharCurse(CommandContext &f_context)
{
    ClientPerson *l_target = targetClient(f_context);
    if (l_target == nullptr) {
        return;
    }

    if (!l_target->hasSanction(sanction::charcurse)) {
        f_context.reply("That player is not charcursed!");
        return;
    }
    const QList<ClientPerson *> l_affected = m_moderation.removeSanction(l_target->ipid, sanction::charcurse);
    for (ClientPerson *l_client : l_affected) {
        for (const ClientIdentity *l_identity : std::as_const(l_client->identities)) {
            m_broadcaster.takenCharacters(*l_identity->area());
        }
    }
    f_context.reply("Uncharcursed player.");
    l_target->active_identity->sendServerMessage("You were uncharcursed.");
}

void CharcurseCommands::registerIn(CommandRegistry &f_registry)
{
    f_registry.registerCommand(
        {.name = QStringLiteral("charcurse"), .permissions = {permission::sanction_charcurse}, .description = QStringLiteral("Restricts a client to the listed characters."), .arguments = {Argument::of("person", "person"), Argument::rest("characters").from("character").orNothing().meaning("names with commas between them")}},
        std::bind_front(&CharcurseCommands::cmdCharCurse, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("uncharcurse"), .permissions = {permission::sanction_charcurse}, .description = QStringLiteral("Lifts a client's character restriction."), .arguments = {Argument::of("person", "person")}},
        std::bind_front(&CharcurseCommands::cmdUnCharCurse, this), QStringLiteral("core"));
}

} // namespace akashi::commands
