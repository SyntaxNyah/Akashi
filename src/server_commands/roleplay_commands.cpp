#include "server_commands/roleplay_commands.h"

#include "akashi/command_context.h"
#include "akashi/command_spec.h"
#include "akashi/logging_categories.h"
#include "akashi/permissions.h"
#include "core/client_session.h"
#include "core/command_service.h"
#include "core/server_context.h"
#include "core/server_settings.h"
#include "protocol/ao2/chat.h"
#include "protocol/ao2/judge.h"
#include "protocol/packet.h"
#include "shared/random.h"
#include "world/area.h"

#include <QTime>

#include <algorithm>

namespace akashi::commands {

static void diceThrower(CommandContext &f_context, int f_sides, int f_dice, bool f_private, int f_modifier = 0)
{
    const int l_max_value = f_context.server()->serverSettings()->max_value();
    // The modifier is client-supplied; bound it to the same range as a face so
    // genRand(...) + f_modifier below cannot signed-overflow. The comparison
    // avoids qAbs(), which is itself UB at INT_MIN.
    if (f_sides < 0 || f_dice < 0 || f_sides > l_max_value || f_dice > f_context.server()->serverSettings()->max_dice() || f_modifier > l_max_value || f_modifier < -l_max_value) {
        f_context.reply("Dice or side number out of bounds.");
        return;
    }
    QStringList l_results;
    for (int i = 1; i <= f_dice; i++) {
        l_results.append(QString::number(CommandContext::genRand(1, f_sides) + f_modifier));
    }
    QString l_total = l_results.join(" ");
    if (f_private) {
        if (f_modifier)
            f_context.reply("You rolled a " + QString::number(f_dice) + "d" + QString::number(f_sides) + "+" + QString::number(f_modifier) + ". Results: " + l_total);
        else
            f_context.reply("You rolled a " + QString::number(f_dice) + "d" + QString::number(f_sides) + ". Results: " + l_total);
        return;
    }
    if (f_modifier)
        f_context.replyToArea(f_context.name() + " rolled a " + QString::number(f_dice) + "d" + QString::number(f_sides) + "+" + QString::number(f_modifier) + ". Results: " + l_total);
    else
        f_context.replyToArea(f_context.name() + " rolled a " + QString::number(f_dice) + "d" + QString::number(f_sides) + ". Results: " + l_total);
}

static QString areaTimer(CommandContext &f_context, int f_area_idx, int f_timer_idx)
{
    akashi::Area *l_area = f_context.server()->areaById(f_area_idx);
    QTimer *l_timer;
    QString l_name = (f_timer_idx == 0) ? "Global timer" : "Timer " + QString::number(f_timer_idx);
    if (f_timer_idx == 0)
        l_timer = f_context.server()->timer;
    else if (f_timer_idx > 0 && f_timer_idx <= 4)
        l_timer = l_area->timers().at(f_timer_idx - 1);
    else
        return "Invalid timer ID.";
    if (l_timer->isActive()) {
        QTime l_current = QTime(0, 0).addMSecs(l_timer->remainingTime());
        return l_name + " is at " + l_current.toString("hh:mm:ss.zzz");
    }
    return l_name + " is inactive.";
}

void cmdCoinFlip(CommandContext &f_context)
{
    QString l_sender_name = f_context.name();
    QStringList l_faces = {"heads", "tails"};
    QString l_face = randomEntry(l_faces);
    f_context.replyToArea(l_sender_name + " flipped a coin and got " + l_face + ".");
}

// Both roll commands; a private roll is only shown to the player.
static void roll(CommandContext &f_context, bool f_private)
{
    int l_sides = 6;
    int l_dice = 1;

    if (f_context.argc() >= 1) {
        QString l_arg = f_context.argument(0);
        if (l_arg.contains('d')) {
            QStringList l_arguments = l_arg.split('d');

            bool l_dice_ok;
            bool l_sides_ok;
            l_dice = l_arguments[0].toInt(&l_dice_ok);
            l_sides = l_arguments[1].toInt(&l_sides_ok);

            if (l_arg.contains('+')) {
                bool l_mod_ok;
                QStringList l_modifier = l_arguments[1].split('+');
                if (l_modifier.size() < 2) {
                    f_context.reply("Invalid dice notation.");
                    return;
                }
                int modifier = l_modifier[1].toInt(&l_mod_ok);
                l_sides = l_modifier[0].toInt(&l_sides_ok);

                if (l_mod_ok && l_dice_ok && l_sides_ok)
                    diceThrower(f_context, l_sides, l_dice, f_private, modifier);
                else
                    f_context.reply("Invalid dice notation.");
                return;
            }
            else if (l_arg.contains('-')) {
                bool l_mod_ok;
                QStringList l_modifier = l_arguments[1].split('-');
                if (l_modifier.size() < 2) {
                    f_context.reply("Invalid dice notation.");
                    return;
                }
                int modifier = l_modifier[1].toInt(&l_mod_ok);
                l_sides = l_modifier[0].toInt(&l_sides_ok);

                if (l_mod_ok && l_dice_ok && l_sides_ok)
                    diceThrower(f_context, l_sides, l_dice, f_private, -modifier);
                else
                    f_context.reply("Invalid dice notation.");
                return;
            }
            else if (l_dice_ok && l_sides_ok) {
                diceThrower(f_context, l_sides, l_dice, f_private);
                return;
            }
            else {
                f_context.reply("Invalid dice notation.");
                return;
            }
        }
        else
            l_sides = std::clamp(l_arg.toInt(), 1, f_context.server()->serverSettings()->max_value());
    }
    if (f_context.argc() == 2)
        l_dice = std::clamp(f_context.argument(1).toInt(), 1, f_context.server()->serverSettings()->max_dice());
    diceThrower(f_context, l_sides, l_dice, f_private);
}

void cmdRoll(CommandContext &f_context)
{
    roll(f_context, false);
}

void cmdRollA(CommandContext &f_context)
{
    QString l_dice_name = f_context.arguments().join(" ");

    if (f_context.server()->diceFaces(l_dice_name).isEmpty()) {
        qCWarning(akashiCommands) << "Unknown dice.";
        f_context.reply("Unknown dice.");
    }
    else {
        QString l_response = randomEntry(f_context.server()->diceFaces(l_dice_name));
        QString l_sender_name = f_context.name();
        f_context.replyToArea(l_sender_name + " rolled from the \"" + l_dice_name + "\" set and got: " + l_response);
    }
}

void cmdRollP(CommandContext &f_context)
{
    roll(f_context, true);
}

void cmdTimer(CommandContext &f_context)
{
    akashi::Area *l_area = f_context.server()->areaById(f_context.areaId());

    if (f_context.argc() == 0) {
        QStringList l_timers;
        l_timers.append("Currently active timers:");
        for (int i = 0; i <= 4; i++) {
            l_timers.append(areaTimer(f_context, l_area->id(), i));
        }
        f_context.reply(l_timers.join("\n"));
        return;
    }

    const int l_timer_id = f_context.number("id");

    if (f_context.argc() == 1) {
        f_context.reply(areaTimer(f_context, l_area->id(), l_timer_id));
        return;
    }

    QTimer *l_requested_timer;
    if (l_timer_id == 0) {
        // Timer 0 is the server-wide one: the spec declares the
        // escalation, so /help shows it and an extension can change it.
        if (!f_context.canPerform(f_context.escalatesTo())) {
            f_context.reply("You are not authorized to alter the global timer.");
            return;
        }
        l_requested_timer = f_context.server()->timer;
    }
    else
        l_requested_timer = l_area->timers().at(l_timer_id - 1);

    bool l_is_global = l_timer_id == 0;
    // Every timer packet leaves through the shared TI builders.
    auto l_send = [&f_context, l_is_global](const akashi::Packet &f_packet) {
        l_is_global ? f_context.server()->broadcast(f_packet) : f_context.server()->broadcast(f_packet, f_context.areaId());
    };

    QTime l_requested_time = QTime::fromString(f_context.argument(1), "hh:mm:ss");
    if (l_requested_time.isValid()) {
        l_requested_timer->setInterval(QTime(0, 0).msecsTo(l_requested_time));
        l_requested_timer->start();
        f_context.reply("Set timer " + QString::number(l_timer_id) + " to " + f_context.argument(1) + ".");
        l_send(ao2::TimerToClient{.timer = l_timer_id, .action = ao2::TIMER_SHOW}.write());
        l_send(ao2::TimerToClient{.timer = l_timer_id, .action = ao2::TIMER_START, .milliseconds = QTime(0, 0).msecsTo(l_requested_time)}.write());
        return;
    }
    else {
        QString l_action = f_context.argument(1);
        if (l_action == "start") {
            l_requested_timer->start();
            f_context.reply("Started timer " + QString::number(l_timer_id) + ".");
            l_send(ao2::TimerToClient{.timer = l_timer_id, .action = ao2::TIMER_SHOW}.write());
            l_send(ao2::TimerToClient{.timer = l_timer_id, .action = ao2::TIMER_START, .milliseconds = QTime(0, 0).msecsTo(QTime(0, 0).addMSecs(l_requested_timer->remainingTime()))}.write());
        }
        else if (l_action == "pause" || l_action == "stop") {
            l_requested_timer->setInterval(l_requested_timer->remainingTime());
            l_requested_timer->stop();
            f_context.reply("Stopped timer " + QString::number(l_timer_id) + ".");
            l_send(ao2::TimerToClient{.timer = l_timer_id, .action = ao2::TIMER_PAUSE, .milliseconds = QTime(0, 0).msecsTo(QTime(0, 0).addMSecs(l_requested_timer->interval()))}.write());
        }
        else if (l_action == "hide" || l_action == "unset") {
            l_requested_timer->setInterval(0);
            l_requested_timer->stop();
            f_context.reply("Hid timer " + QString::number(l_timer_id) + ".");
            l_send(ao2::TimerToClient{.timer = l_timer_id, .action = ao2::TIMER_HIDE}.write());
        }
        else {
            f_context.reply("A timer takes a time like 00:05:00, or start, pause or hide.");
        }
    }
}

void cmdNotecard(CommandContext &f_context)
{
    akashi::Area *l_area = f_context.server()->areaById(f_context.areaId());
    QString l_notecard = f_context.arguments().join(" ");
    l_area->addNotecard(f_context.character(), l_notecard);
    f_context.replyToArea(f_context.character() + " wrote a note card.");
}

void cmdNotecardClear(CommandContext &f_context)
{
    akashi::Area *l_area = f_context.server()->areaById(f_context.areaId());
    if (!l_area->addNotecard(f_context.character(), QString())) {
        f_context.replyToArea(f_context.character() + " erased their note card.");
    }
}

void cmdNotecardReveal(CommandContext &f_context)
{
    akashi::Area *l_area = f_context.server()->areaById(f_context.areaId());
    const QStringList l_notecards = l_area->takeNotecards();

    if (l_notecards.isEmpty()) {
        f_context.reply("There are no cards to reveal in this area.");
        return;
    }

    QString l_message("Note cards have been revealed.\n");
    l_message.append(l_notecards.join(""));

    f_context.replyToArea(l_message);
}

void cmd8Ball(CommandContext &f_context)
{
    if (f_context.server()->magic8BallAnswers().isEmpty()) {
        qCWarning(akashiCommands) << "8ball.txt is empty!";
        f_context.reply("8ball.txt is empty.");
    }
    else {
        QString l_response = randomEntry(f_context.server()->magic8BallAnswers());
        QString l_sender_name = f_context.name();
        QString l_sender_message = f_context.arguments().join(" ");
        f_context.replyToArea(l_sender_name + " asked the magic 8-ball, \"" + l_sender_message + "\" and the answer is: " + l_response);
    }
}

void cmdSubtheme(CommandContext &f_context)
{
    QString l_subtheme = f_context.arguments().join(" ");
    const QVector<akashi::ClientSession *> l_clients = f_context.server()->clients();
    for (akashi::ClientSession *l_client : l_clients) {
        if (l_client->areaId() == f_context.areaId())
            l_client->sendPacket(ao2::SubthemeToClient{.name = l_subtheme, .reload = true}.write());
    }
    f_context.replyToArea("Subtheme was set to " + l_subtheme);
}

void registerRoleplayCommands(CommandService &f_registry)
{
    f_registry.registerCommand(
        {.name = QStringLiteral("coinflip"), .permissions = {permission::roleplay_coinflip}, .description = QStringLiteral("Flips a coin for the area to see.")},
        cmdCoinFlip, QStringLiteral("core"));
    f_registry.registerCommand(
        {.name = QStringLiteral("roll"), .aliases = {"r"}, .permissions = {permission::roleplay_roll}, .description = QStringLiteral("Rolls dice for the area to see."), .arguments = {Argument::text("faces").meaning("a number, or dice like 2d6+1").orNothing(), Argument::number("dice").atLeast(1).orNothing()}},
        cmdRoll, QStringLiteral("core"));
    f_registry.registerCommand(
        {.name = QStringLiteral("rolla"), .permissions = {permission::roleplay_rolla}, .description = QStringLiteral("Rolls a named die from the dice config."), .arguments = {Argument::rest("name")}},
        cmdRollA, QStringLiteral("core"));
    f_registry.registerCommand(
        {.name = QStringLiteral("rollp"), .permissions = {permission::roleplay_rollp}, .description = QStringLiteral("Rolls dice only you and the moderators see."), .arguments = {Argument::text("faces").meaning("a number, or dice like 2d6+1").orNothing(), Argument::number("dice").atLeast(1).orNothing()}},
        cmdRollP, QStringLiteral("core"));
    {
        CommandSpec l_timer;
        l_timer.name = QStringLiteral("timer");
        l_timer.permissions = {permission::cm_timer};
        l_timer.usage = QStringLiteral("/timer [id] [time|start|pause|hide]");
        l_timer.arguments = {Argument::number("id").between(0, 4).orNothing(), Argument::text("action").meaning("a time like 00:05:00, or start, pause or hide").orNothing()};
        l_timer.description = QStringLiteral("Shows or controls the area's timers.");
        l_timer.escalates_to = permission::timer_global;
        l_timer.escalates_when = QStringLiteral("altering timer 0, the server-wide one");
        f_registry.registerCommand(l_timer, cmdTimer, QStringLiteral("core"));
    }
    f_registry.registerCommand(
        {.name = QStringLiteral("notecard"), .permissions = {permission::roleplay_notecard}, .description = QStringLiteral("Writes your hidden notecard."), .arguments = {Argument::rest("message")}},
        cmdNotecard, QStringLiteral("core"));
    f_registry.registerCommand(
        {.name = QStringLiteral("notecard_clear"), .aliases = {"clear_notecard", "notecardclear"}, .permissions = {permission::roleplay_notecard_clear}, .description = QStringLiteral("Clears your notecard.")},
        cmdNotecardClear, QStringLiteral("core"));
    f_registry.registerCommand(
        {.name = QStringLiteral("notecard_reveal"), .aliases = {"reveal_notecard", "notecardreveal"}, .permissions = {permission::cm_notecard_reveal}, .description = QStringLiteral("Reveals every notecard in the area.")},
        cmdNotecardReveal, QStringLiteral("core"));
    f_registry.registerCommand(
        {.name = QStringLiteral("8ball"), .permissions = {permission::roleplay_8ball}, .description = QStringLiteral("Asks the magic 8-ball a question."), .arguments = {Argument::rest("question")}},
        cmd8Ball, QStringLiteral("core"));
    f_registry.registerCommand(
        {.name = QStringLiteral("subtheme"), .permissions = {permission::cm_subtheme}, .description = QStringLiteral("Switches the area's client subtheme."), .arguments = {Argument::rest("name")}},
        cmdSubtheme, QStringLiteral("core"));
}

} // namespace akashi::commands
