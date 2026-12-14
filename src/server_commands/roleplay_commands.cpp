#include "server_commands/roleplay_commands.h"

#include "akashi/command_context.h"
#include "akashi/command_spec.h"
#include "akashi/logging_categories.h"
#include "akashi/permissions.h"
#include "commands/command_registry.h"
#include "core/actions/notecard_actions.h"
#include "core/actions/timer_actions.h"
#include "core/broadcaster.h"
#include "core/client_identity.h"
#include "core/server_settings.h"
#include "core/text_data.h"
#include "protocol/ao2/chat.h"
#include "protocol/ao2/judge.h"
#include "server_commands/command_helpers.h"
#include "shared/random.h"
#include "world/area.h"
#include "world/world.h"

#include <QHash>
#include <QRegularExpression>
#include <QTime>

#include <algorithm>
#include <functional>

namespace akashi::commands {

RoleplayCommands::RoleplayCommands(NotecardActions &f_notecard_actions, TimerActions &f_timer_actions, World &f_world, const ServerSettings &f_settings, const Broadcaster &f_broadcaster, const TextData &f_texts) :
    m_notecard_actions(f_notecard_actions),
    m_timer_actions(f_timer_actions),
    m_world(f_world),
    m_settings(f_settings),
    m_broadcaster(f_broadcaster),
    m_texts(f_texts)
{}

void RoleplayCommands::diceThrower(CommandContext &f_context, int f_sides, int f_dice, bool f_private, int f_modifier)
{
    const int l_max_value = m_settings.max_value();
    // The modifier is client-supplied; bound it to the same range as a face so
    // genRand(...) + f_modifier below cannot signed-overflow. The comparison
    // avoids qAbs(), which is itself UB at INT_MIN.
    if (f_sides < 1 || f_dice < 1 || f_sides > l_max_value || f_dice > m_settings.max_dice() || f_modifier > l_max_value || f_modifier < -l_max_value) {
        f_context.reply("Dice or side number out of bounds.");
        return;
    }
    const QString l_modifier_text = (f_modifier > 0 ? "+" : "") + QString::number(f_modifier);
    QStringList l_results;
    for (int i = 1; i <= f_dice; i++) {
        l_results.append(QString::number(CommandContext::genRand(1, f_sides) + f_modifier));
    }
    QString l_total = l_results.join(" ");
    if (f_private) {
        if (f_modifier)
            f_context.reply("You rolled a " + QString::number(f_dice) + "d" + QString::number(f_sides) + l_modifier_text + ". Results: " + l_total);
        else
            f_context.reply("You rolled a " + QString::number(f_dice) + "d" + QString::number(f_sides) + ". Results: " + l_total);
        return;
    }
    if (f_modifier)
        f_context.replyToArea(f_context.name() + " rolled a " + QString::number(f_dice) + "d" + QString::number(f_sides) + l_modifier_text + ". Results: " + l_total);
    else
        f_context.replyToArea(f_context.name() + " rolled a " + QString::number(f_dice) + "d" + QString::number(f_sides) + ". Results: " + l_total);
}

QString RoleplayCommands::describeTimer(CommandContext &f_context, int f_number)
{
    const Countdown *l_timer = f_number == 0 ? &m_world.timer() : f_context.area()->timer(f_number);
    if (!l_timer) {
        return "Invalid timer ID.";
    }
    const QString l_name = (f_number == 0) ? "Global timer" : "Timer " + QString::number(f_number);
    return l_timer->isRunning() ? l_name + " is at " + QTime(0, 0).addMSecs(int(l_timer->remaining())).toString("hh:mm:ss.zzz") : l_name + " is inactive.";
}

static void cmdCoinFlip(CommandContext &f_context)
{
    QString l_sender_name = f_context.name();
    QStringList l_faces = {"heads", "tails"};
    QString l_face = randomEntry(l_faces);
    f_context.replyToArea(l_sender_name + " flipped a coin and got " + l_face + ".");
}

// Both roll commands; a private roll is only shown to the player.
void RoleplayCommands::roll(CommandContext &f_context, bool f_private)
{
    int l_sides = 6;
    int l_dice = 1;
    int l_modifier = 0;

    if (f_context.argc() >= 1) {
        // 20, 2d6, d20 or 2d6+1. A number too big to read is out of bounds anyway.
        static const QRegularExpression l_dice_pattern(QStringLiteral("^(?:(\\d*)d)?(\\d{1,9})([+-]\\d{1,9})?$"));
        const QRegularExpressionMatch l_match = l_dice_pattern.match(f_context.argument(0));
        if (!l_match.hasMatch()) {
            f_context.reply("Invalid dice notation.");
            return;
        }
        l_sides = l_match.captured(2).toInt();
        if (l_match.hasCaptured(1)) {
            l_dice = l_match.captured(1).isEmpty() ? 1 : l_match.captured(1).toInt();
            diceThrower(f_context, l_sides, l_dice, f_private, l_match.captured(3).toInt());
            return;
        }
        l_modifier = l_match.captured(3).toInt();
        l_sides = std::clamp(l_sides, 1, m_settings.max_value());
    }
    if (f_context.argc() == 2)
        l_dice = std::clamp(f_context.argument(1).toInt(), 1, m_settings.max_dice());
    diceThrower(f_context, l_sides, l_dice, f_private, l_modifier);
}

void RoleplayCommands::cmdRoll(CommandContext &f_context)
{
    roll(f_context, false);
}

void RoleplayCommands::cmdRollA(CommandContext &f_context)
{
    QString l_dice_name = f_context.arguments().join(" ");

    if (m_texts.dice_faces.value(l_dice_name).isEmpty()) {
        qCWarning(akashiCommands) << "Unknown dice.";
        f_context.reply("Unknown dice.");
    }
    else {
        QString l_response = randomEntry(m_texts.dice_faces.value(l_dice_name));
        QString l_sender_name = f_context.name();
        f_context.replyToArea(l_sender_name + " rolled from the \"" + l_dice_name + "\" set and got: " + l_response);
    }
}

void RoleplayCommands::cmdRollP(CommandContext &f_context)
{
    roll(f_context, true);
}

void RoleplayCommands::cmdTimer(CommandContext &f_context)
{
    using Step = TimerChange::Step;
    if (f_context.argc() == 0) {
        QStringList l_timers("Currently active timers:");
        for (int i = 0; i <= 4; i++) {
            l_timers.append(describeTimer(f_context, i));
        }
        f_context.reply(l_timers.join("\n"));
        return;
    }
    const int l_number = f_context.number("id");
    if (f_context.argc() == 1) {
        f_context.reply(describeTimer(f_context, l_number));
        return;
    }
    if (l_number == 0 && !f_context.canPerform(f_context.escalatesTo())) {
        f_context.reply("You are not authorized to alter the global timer.");
        return;
    }

    static const QHash<QString, Step> s_steps = {{"start", Step::Start}, {"pause", Step::Pause}, {"stop", Step::Pause}, {"hide", Step::Hide}, {"unset", Step::Hide}};
    const QString l_wish = f_context.argument(1);
    const QTime l_time = QTime::fromString(l_wish, "hh:mm:ss");
    if (!l_time.isValid() && !s_steps.contains(l_wish)) {
        f_context.reply("A timer takes a time like 00:05:00, or start, pause or hide.");
        return;
    }
    const TimerChange l_change = l_time.isValid() ? TimerChange{l_number, Step::Set, l_time.msecsSinceStartOfDay()} : TimerChange{l_number, s_steps.value(l_wish)};
    replyWith(f_context, m_timer_actions.change(f_context.identity().actor(), f_context.areaId(), l_change));
}

void RoleplayCommands::writeNotecard(CommandContext &f_context, const QString &f_text)
{
    replyWith(f_context, m_notecard_actions.write(f_context.identity().actor(), f_context.areaId(), {f_text}));
}

void RoleplayCommands::cmdNotecard(CommandContext &f_context)
{
    writeNotecard(f_context, f_context.arguments().join(" "));
}

void RoleplayCommands::cmdNotecardClear(CommandContext &f_context)
{
    writeNotecard(f_context, QString());
}

void RoleplayCommands::cmdNotecardReveal(CommandContext &f_context)
{
    replyWith(f_context, m_notecard_actions.reveal(f_context.identity().actor(), f_context.areaId()));
}

void RoleplayCommands::cmd8Ball(CommandContext &f_context)
{
    if (m_texts.magic_8ball.isEmpty()) {
        qCWarning(akashiCommands) << "8ball.txt is empty!";
        f_context.reply("8ball.txt is empty.");
    }
    else {
        QString l_response = randomEntry(m_texts.magic_8ball);
        QString l_sender_name = f_context.name();
        QString l_sender_message = f_context.arguments().join(" ");
        f_context.replyToArea(l_sender_name + " asked the magic 8-ball, \"" + l_sender_message + "\" and the answer is: " + l_response);
    }
}

void RoleplayCommands::cmdSubtheme(CommandContext &f_context)
{
    QString l_subtheme = f_context.arguments().join(" ");
    m_broadcaster.toArea(ao2::SubthemeToClient{.name = l_subtheme, .reload = true}.write(), f_context.areaId());
    f_context.replyToArea("Subtheme was set to " + l_subtheme);
}

void RoleplayCommands::registerIn(CommandRegistry &f_registry)
{
    f_registry.registerCommand(
        {.name = QStringLiteral("coinflip"), .permissions = {permission::roleplay_coinflip}, .description = QStringLiteral("Flips a coin for the area to see.")},
        cmdCoinFlip, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("roll"), .aliases = {"r"}, .permissions = {permission::roleplay_roll}, .description = QStringLiteral("Rolls dice for the area to see."), .arguments = {Argument::text("faces").meaning("a number, or dice like 2d6+1").orNothing(), Argument::number("dice").atLeast(1).orNothing()}},
        std::bind_front(&RoleplayCommands::cmdRoll, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("rolla"), .permissions = {permission::roleplay_rolla}, .description = QStringLiteral("Rolls a named die from the dice config."), .arguments = {Argument::rest("name").from("dice")}},
        std::bind_front(&RoleplayCommands::cmdRollA, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("rollp"), .permissions = {permission::roleplay_rollp}, .description = QStringLiteral("Rolls dice only you and the moderators see."), .arguments = {Argument::text("faces").meaning("a number, or dice like 2d6+1").orNothing(), Argument::number("dice").atLeast(1).orNothing()}},
        std::bind_front(&RoleplayCommands::cmdRollP, this), QStringLiteral("core"));

    {
        CommandSpec l_timer;
        l_timer.name = QStringLiteral("timer");
        l_timer.permissions = {permission::cm_timer};
        l_timer.usage = QStringLiteral("/timer [id] [time|start|pause|hide]");
        l_timer.arguments = {Argument::number("id").between(0, 4).orNothing(), Argument::text("action").suggesting({"start", "pause", "hide", "00:05:00"}).meaning("a time like 00:05:00, or start, pause or hide").orNothing()};
        l_timer.description = QStringLiteral("Shows or controls the area's timers.");
        l_timer.escalates_to = permission::timer_global;
        l_timer.escalates_when = QStringLiteral("altering timer 0, the server-wide one");
        f_registry.registerCommand(l_timer, std::bind_front(&RoleplayCommands::cmdTimer, this), QStringLiteral("core"));
    }

    f_registry.registerCommand(
        {.name = QStringLiteral("notecard"), .permissions = {permission::roleplay_notecard}, .description = QStringLiteral("Writes your hidden notecard."), .arguments = {Argument::rest("message")}},
        std::bind_front(&RoleplayCommands::cmdNotecard, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("notecard_clear"), .aliases = {"clear_notecard", "notecardclear"}, .permissions = {permission::roleplay_notecard_clear}, .description = QStringLiteral("Clears your notecard.")},
        std::bind_front(&RoleplayCommands::cmdNotecardClear, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("notecard_reveal"), .aliases = {"reveal_notecard", "notecardreveal"}, .permissions = {permission::cm_notecard_reveal}, .description = QStringLiteral("Reveals every notecard in the area.")},
        std::bind_front(&RoleplayCommands::cmdNotecardReveal, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("8ball"), .permissions = {permission::roleplay_8ball}, .description = QStringLiteral("Asks the magic 8-ball a question."), .arguments = {Argument::rest("question")}},
        std::bind_front(&RoleplayCommands::cmd8Ball, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("subtheme"), .permissions = {permission::cm_subtheme}, .description = QStringLiteral("Switches the area's client subtheme."), .arguments = {Argument::rest("name")}},
        std::bind_front(&RoleplayCommands::cmdSubtheme, this), QStringLiteral("core"));
}

} // namespace akashi::commands
