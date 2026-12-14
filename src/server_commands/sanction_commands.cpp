#include "server_commands/sanction_commands.h"

#include "akashi/command_context.h"
#include "akashi/command_spec.h"
#include "akashi/permissions.h"
#include "akashi/sanctions.h"
#include "commands/command_registry.h"
#include "core/client_identity.h"
#include "core/client_person.h"
#include "core/moderation_service.h"
#include "core/player_directory.h"
#include "core/sanction_store.h"
#include "core/server_settings.h"
#include "core/text_data.h"
#include "server_commands/command_helpers.h"
#include "shared/random.h"

#include <QDateTime>

#include <algorithm>
#include <functional>
#include <optional>

namespace akashi::commands {

SanctionCommands::SanctionCommands(const PlayerDirectory &f_players, const SanctionStore &f_sanctions, const ServerSettings &f_settings, CoreModerationService &f_moderation, const TextData &f_texts) :
    m_players(f_players),
    m_sanctions(f_sanctions),
    m_settings(f_settings),
    m_moderation(f_moderation),
    m_texts(f_texts)
{}

void SanctionCommands::cmdGimp(CommandContext &f_context)
{
    sanctionTarget(f_context, sanction::gimped, "That player is already gimped!", "Gimped player.", "You have been gimped!");
}

void SanctionCommands::cmdUngimp(CommandContext &f_context)
{
    unsanctionTarget(f_context, sanction::gimped, "That player is not gimped!", "Ungimped player.", "A moderator has ungimped you!");
}

void SanctionCommands::cmdDisemvowel(CommandContext &f_context)
{
    sanctionTarget(f_context, sanction::disemvoweled, "That player is already disemvoweled!", "Disemvoweled player.", "You have been disemvoweled!");
}

void SanctionCommands::cmdUnDisemvowel(CommandContext &f_context)
{
    unsanctionTarget(f_context, sanction::disemvoweled, "That player is not disemvoweled!", "Undisemvoweled player.", "A moderator has undisemvoweled you!");
}

void SanctionCommands::cmdShake(CommandContext &f_context)
{
    sanctionTarget(f_context, sanction::shaken, "That player is already shaken!", "Shook player.", "A moderator has shaken your words!");
}

void SanctionCommands::cmdUnShake(CommandContext &f_context)
{
    unsanctionTarget(f_context, sanction::shaken, "That player is not shaken!", "Unshook player.", "A moderator has unshook you!");
}

void SanctionCommands::cmdMedieval(CommandContext &f_context)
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

void SanctionCommands::cmdUnmedieval(CommandContext &f_context)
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

void SanctionCommands::cmdLiftSanction(CommandContext &f_context)
{
    const Person l_person = personArgument(f_context);
    const QString l_sanction = f_context.argument(1).toLower();
    const QList<SanctionInfo> l_rows = m_sanctions.activeFor(l_person.ipid, l_person.hwid, 0);
    if (std::none_of(l_rows.begin(), l_rows.end(), [&](const SanctionInfo &f_row) { return f_row.sanction == l_sanction; })) {
        f_context.reply("No stored \"" + l_sanction + "\" sanction for " + describePerson(l_person) + ".");
        return;
    }
    m_moderation.removeSanction(l_person.ipid, l_sanction, l_person.hwid);
    f_context.reply("Lifted \"" + l_sanction + "\" from " + describePerson(l_person) + ".");
}

bool SanctionCommands::applySanction(CommandContext &f_context, TargetPlayer &f_target, const QString &f_sanction_id, const QString &f_data)
{
    // Staff protection lives at administration time, the one spot that
    // covers block sanctions, text transforms and charcurse alike; only
    // super reaches past it.
    if (f_target.canPerform(akashi::permission::sanction_immune) && !f_context.canPerform(akashi::permission::super)) {
        f_context.reply("That player is protected from sanctions.");
        return false;
    }
    const QString l_moderator = moderatorFor(f_context, m_settings, "moderator");
    const std::optional<QDateTime> l_until = f_context.has("until") ? std::optional(f_context.value("until").toDateTime()) : std::nullopt;
    // The issuer never sweeps themselves in by sharing an IP or machine
    // with the target; targeting their own id on purpose still works.
    ClientPerson *l_exempt = nullptr;
    if (&f_target.identity().person() != &f_context.identity().person()) {
        l_exempt = &f_context.identity().person();
    }
    m_moderation.applySanction(f_target.ipid(), f_target.hwid(), f_sanction_id, l_moderator, l_until, f_data, l_exempt);
    if (l_until.has_value()) {
        f_context.reply("The sanction lifts itself " + l_until->toString("yyyy-MM-dd hh:mm") + ".");
    }
    return true;
}

void SanctionCommands::liftSanction(CommandContext &f_context, TargetPlayer &f_target, const QString &f_sanction_id)
{
    m_moderation.removeSanction(f_target.ipid(), f_sanction_id);
}

bool SanctionCommands::sanctionWithoutPlayer(CommandContext &f_context, const QString &f_sanction_id, bool f_lifts)
{
    const Person l_person = personArgument(f_context);
    if (l_person.client_id >= 0) {
        return false;
    }
    if (f_lifts) {
        m_moderation.removeSanction(l_person.ipid, f_sanction_id, l_person.hwid);
        f_context.reply("Lifted \"" + f_sanction_id + "\" from " + describePerson(l_person) + ".");
        return true;
    }
    // Sanctions are stored under the IPID.
    if (l_person.ipid.isEmpty()) {
        f_context.reply("Nobody with this hardware ID has been here since the server started. Use their IPID, or /ban.");
        return true;
    }
    const QList<ClientPerson *> l_online = m_players.clientsOfPerson(l_person.ipid, l_person.hwid);
    const bool l_is_protected = std::any_of(l_online.begin(), l_online.end(), [](const ClientPerson *f_client) { return f_client->active_identity->canPerform(akashi::permission::sanction_immune); });
    if (l_is_protected && !f_context.canPerform(akashi::permission::super)) {
        f_context.reply("That player is protected from sanctions.");
        return true;
    }
    const std::optional<QDateTime> l_until = f_context.has("until") ? std::optional(f_context.value("until").toDateTime()) : std::nullopt;
    const auto l_affected = m_moderation.applySanction(l_person.ipid, l_person.hwid, f_sanction_id, moderatorFor(f_context, m_settings, "moderator"), l_until, {}, &f_context.identity().person());
    f_context.reply("Put \"" + f_sanction_id + "\" on " + describePerson(l_person) + (l_until ? ", until " + l_until->toString("yyyy-MM-dd hh:mm") : QString()) +
                    (l_affected.isEmpty() ? ". It waits until they come back." : "."));
    return true;
}

void SanctionCommands::sanctionTarget(CommandContext &f_context, const QString &f_sanction_id, const QString &f_already, const QString &f_done, const QString &f_told)
{
    if (sanctionWithoutPlayer(f_context, f_sanction_id, false)) {
        return;
    }
    auto l_target = f_context.resolveTarget();
    if (!l_target) {
        return;
    }
    const bool l_was_sanctioned = l_target->hasSanction(f_sanction_id);
    if (!applySanction(f_context, *l_target, f_sanction_id)) {
        return;
    }
    if (l_was_sanctioned) {
        f_context.reply(f_already);
        return;
    }
    f_context.reply(f_done);
    l_target->reply(f_told + " " + randomEntry(m_texts.reprimands));
}

void SanctionCommands::unsanctionTarget(CommandContext &f_context, const QString &f_sanction_id, const QString &f_not_sanctioned, const QString &f_done, const QString &f_told)
{
    if (sanctionWithoutPlayer(f_context, f_sanction_id, true)) {
        return;
    }
    auto l_target = f_context.resolveTarget();
    if (!l_target) {
        return;
    }
    const bool l_was_sanctioned = l_target->hasSanction(f_sanction_id);
    liftSanction(f_context, *l_target, f_sanction_id);
    if (!l_was_sanctioned) {
        f_context.reply(f_not_sanctioned);
        return;
    }
    f_context.reply(f_done);
    l_target->reply(f_told + " " + randomEntry(m_texts.praises));
}

void SanctionCommands::cmdMute(CommandContext &f_context)
{
    sanctionTarget(f_context, akashi::sanction::muted, "That player is already muted!", "Muted player.", "You were muted by a moderator.");
}

void SanctionCommands::cmdUnmute(CommandContext &f_context)
{
    unsanctionTarget(f_context, akashi::sanction::muted, "That player is not muted!", "Unmuted player.", "You were unmuted by a moderator.");
}

void SanctionCommands::cmdOocMute(CommandContext &f_context)
{
    sanctionTarget(f_context, akashi::sanction::ooc_muted, "That player is already OOC muted!", "OOC muted player.", "You were OOC muted by a moderator.");
}

void SanctionCommands::cmdOocUnmute(CommandContext &f_context)
{
    unsanctionTarget(f_context, akashi::sanction::ooc_muted, "That player is not OOC muted!", "OOC unmuted player.", "You were OOC unmuted by a moderator.");
}

void SanctionCommands::cmdBlockWtce(CommandContext &f_context)
{
    sanctionTarget(f_context, akashi::sanction::wtce_blocked, "That player is already judge blocked!", "Revoked player's access to judge controls.", "A moderator revoked your judge controls access.");
}

void SanctionCommands::cmdUnblockWtce(CommandContext &f_context)
{
    unsanctionTarget(f_context, akashi::sanction::wtce_blocked, "That player is not judge blocked!", "Restored player's access to judge controls.", "A moderator restored your judge controls access.");
}

void SanctionCommands::cmdBlockDj(CommandContext &f_context)
{
    sanctionTarget(f_context, akashi::sanction::dj_blocked, "That player is already DJ blocked!", "DJ blocked player.", "You were blocked from changing the music by a moderator.");
}

void SanctionCommands::cmdUnblockDj(CommandContext &f_context)
{
    unsanctionTarget(f_context, akashi::sanction::dj_blocked, "That player is not DJ blocked!", "DJ permissions restored to player.", "A moderator restored your music permissions.");
}

void SanctionCommands::registerIn(CommandRegistry &f_registry)
{
    f_registry.registerCommand(
        {.name = QStringLiteral("mute"), .permissions = {akashi::permission::sanction_mute}, .description = QStringLiteral("Mutes a client, until a time like 1d12h, friday or 01.01.2028 18:00 if one is given."), .arguments = {Argument::of("person", "person"), Argument::of("until", "until").suggesting({"30m", "1d", "7d"}).toTheEnd().orNothing()}},
        std::bind_front(&SanctionCommands::cmdMute, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("unmute"), .permissions = {akashi::permission::sanction_mute}, .description = QStringLiteral("Unmutes a client."), .arguments = {Argument::of("person", "person")}},
        std::bind_front(&SanctionCommands::cmdUnmute, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("ooc_mute"), .aliases = {QStringLiteral("mute_ooc"), QStringLiteral("oocmute")}, .permissions = {akashi::permission::sanction_ooc_mute}, .description = QStringLiteral("OOC-mutes a client, until a time like 1d12h, friday or 01.01.2028 18:00 if one is given."), .arguments = {Argument::of("person", "person"), Argument::of("until", "until").suggesting({"30m", "1d", "7d"}).toTheEnd().orNothing()}},
        std::bind_front(&SanctionCommands::cmdOocMute, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("ooc_unmute"), .aliases = {QStringLiteral("unmute_ooc"), QStringLiteral("oocunmute")}, .permissions = {akashi::permission::sanction_ooc_mute}, .description = QStringLiteral("OOC-unmutes a client."), .arguments = {Argument::of("person", "person")}},
        std::bind_front(&SanctionCommands::cmdOocUnmute, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("block_wtce"), .aliases = {QStringLiteral("blockwtce")}, .permissions = {akashi::permission::sanction_block_wtce}, .description = QStringLiteral("Blocks a client from using judge controls, until a time like 1d12h if one is given."), .arguments = {Argument::of("person", "person"), Argument::of("until", "until").suggesting({"30m", "1d", "7d"}).toTheEnd().orNothing()}},
        std::bind_front(&SanctionCommands::cmdBlockWtce, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("unblock_wtce"), .aliases = {QStringLiteral("unblockwtce")}, .permissions = {akashi::permission::sanction_block_wtce}, .description = QStringLiteral("Restores a client's judge controls."), .arguments = {Argument::of("person", "person")}},
        std::bind_front(&SanctionCommands::cmdUnblockWtce, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("block_dj"), .aliases = {QStringLiteral("blockdj")}, .permissions = {akashi::permission::sanction_block_dj}, .description = QStringLiteral("Blocks a client from changing music, until a time like 1d12h if one is given."), .arguments = {Argument::of("person", "person"), Argument::of("until", "until").suggesting({"30m", "1d", "7d"}).toTheEnd().orNothing()}},
        std::bind_front(&SanctionCommands::cmdBlockDj, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("unblock_dj"), .aliases = {QStringLiteral("unblockdj")}, .permissions = {akashi::permission::sanction_block_dj}, .description = QStringLiteral("Restores a client's music permissions."), .arguments = {Argument::of("person", "person")}},
        std::bind_front(&SanctionCommands::cmdUnblockDj, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("gimp"), .permissions = {permission::sanction_gimp}, .description = QStringLiteral("Replaces a client's IC messages with canned lines, until a time like 1d12h if one is given."), .arguments = {Argument::of("person", "person"), Argument::of("until", "until").suggesting({"30m", "1d", "7d"}).toTheEnd().orNothing()}},
        std::bind_front(&SanctionCommands::cmdGimp, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("ungimp"), .permissions = {permission::sanction_gimp}, .description = QStringLiteral("Lifts a client's gimp."), .arguments = {Argument::of("person", "person")}},
        std::bind_front(&SanctionCommands::cmdUngimp, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("disemvowel"), .permissions = {permission::sanction_disemvowel}, .description = QStringLiteral("Strips the vowels from a client's IC messages, until a time like 1d12h if one is given."), .arguments = {Argument::of("person", "person"), Argument::of("until", "until").suggesting({"30m", "1d", "7d"}).toTheEnd().orNothing()}},
        std::bind_front(&SanctionCommands::cmdDisemvowel, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("undisemvowel"), .permissions = {permission::sanction_disemvowel}, .description = QStringLiteral("Gives a client their vowels back."), .arguments = {Argument::of("person", "person")}},
        std::bind_front(&SanctionCommands::cmdUnDisemvowel, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("shake"), .permissions = {permission::sanction_shake}, .description = QStringLiteral("Shuffles the words of a client's IC messages, until a time like 1d12h if one is given."), .arguments = {Argument::of("person", "person"), Argument::of("until", "until").suggesting({"30m", "1d", "7d"}).toTheEnd().orNothing()}},
        std::bind_front(&SanctionCommands::cmdShake, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("unshake"), .permissions = {permission::sanction_shake}, .description = QStringLiteral("Stops shuffling a client's IC messages."), .arguments = {Argument::of("person", "person")}},
        std::bind_front(&SanctionCommands::cmdUnShake, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("medieval"), .permissions = {permission::sanction_medieval}, .description = QStringLiteral("Makes a client speak in medieval English, until a time like 1d12h if one is given."), .arguments = {Argument::of("person", "person"), Argument::of("until", "until").suggesting({"30m", "1d", "7d"}).toTheEnd().orNothing()}},
        std::bind_front(&SanctionCommands::cmdMedieval, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("unmedieval"), .permissions = {permission::sanction_medieval}, .description = QStringLiteral("Returns a client to plain speech."), .arguments = {Argument::of("person", "person")}},
        std::bind_front(&SanctionCommands::cmdUnmedieval, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("lift_sanction"), .aliases = {QStringLiteral("liftsanction")}, .permissions = {akashi::permission::sanction_mute, akashi::permission::sanction_ooc_mute, akashi::permission::sanction_block_dj, akashi::permission::sanction_block_wtce, akashi::permission::sanction_gimp, akashi::permission::sanction_disemvowel, akashi::permission::sanction_shake, akashi::permission::sanction_medieval, akashi::permission::sanction_charcurse}, .description = QStringLiteral("Lifts a stored sanction by IPID, whether the person is online or not."), .arguments = {Argument::of("person", "person"), Argument::text("sanction").from("sanction")}},
        std::bind_front(&SanctionCommands::cmdLiftSanction, this), QStringLiteral("core"));
}

} // namespace akashi::commands
