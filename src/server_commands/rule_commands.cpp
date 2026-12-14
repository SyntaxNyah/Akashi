#include "server_commands/rule_commands.h"

#include "akashi/command_context.h"
#include "akashi/log_event.h"
#include "akashi/permissions.h"
#include "commands/command_registry.h"
#include "core/actions.h"
#include "core/core_rules.h"
#include "core/events.h"
#include "core/log_service.h"
#include "core/permission_setup.h"
#include "core/world_editor.h"
#include "world/area.h"
#include "world/floor.h"
#include "world/rule_registry.h"
#include "world/world.h"

#include <functional>
#include <optional>

namespace akashi::commands {

RuleCommands::RuleCommands(World &f_world, WorldEditor &f_world_editor, PermissionSetup &f_permission_setup, const RuleRegistry &f_rules, const Actions &f_actions, LogService &f_log) :
    m_world(f_world),
    m_world_editor(f_world_editor),
    m_permission_setup(f_permission_setup),
    m_rules(f_rules),
    m_actions(f_actions),
    m_log(f_log)
{}

static QString stepName(RuleStep f_step)
{
    switch (f_step) {
    case RuleStep::Change:
        return QStringLiteral("change");
    case RuleStep::Check:
        return QStringLiteral("check");
    case RuleStep::Done:
        break;
    }
    return QStringLiteral("done");
}

// Rule mutations are moderator actions; the audit line names who did it.
void RuleCommands::logRuleChange(CommandContext &f_context, const QString &f_command, const QString &f_description)
{
    QString l_actor = f_context.moderatorName();
    if (l_actor.isEmpty())
        l_actor = f_context.character();
    if (l_actor.isEmpty())
        l_actor = f_context.name();
    m_log.log({.type = log_type::CMD,
               .area = f_context.areaName(),
               .char_name = f_context.character(),
               .ooc_name = f_context.name(),
               .ipid = f_context.ipid(),
               .message = f_command,
               .args = f_description,
               .moderator = l_actor});
}

// Turns "message=No talking in court" into {message: "No talking in court"};
// a token without '=' continues the value of the key before it.
static QVariantMap parseSettings(const QStringList &f_tokens)
{
    QVariantMap l_settings;
    QString l_key;
    for (const QString &l_token : f_tokens) {
        const int l_split = l_token.indexOf(QLatin1Char('='));
        if (l_split > 0) {
            l_key = l_token.left(l_split);
            l_settings.insert(l_key, l_token.mid(l_split + 1));
        }
        else if (!l_key.isEmpty()) {
            l_settings.insert(l_key, l_settings.value(l_key).toString() + QStringLiteral(" ") + l_token);
        }
    }
    return l_settings;
}

bool RuleCommands::addRuleTo(CommandContext &f_context, const QString &f_action, const QString &f_rule, const QStringList &f_settings, QVector<AreaRule> &f_rules)
{
    if (const Refusal l_problem = ruleProblem(m_rules, m_actions, f_action, f_rule)) {
        f_context.reply(*l_problem + " See /ruletypes.");
        // It may be for something that a plugin tells of.
        if (!m_rules.knows(f_rule) || m_rules.stepOf(f_rule) != RuleStep::Done) {
            return false;
        }
    }
    const QVariantMap l_settings = parseSettings(f_settings);
    f_rules.append({.action = f_action, .rule = f_rule, .settings = l_settings, .owner_id = QStringLiteral("command"), .function = m_rules.build(f_rule, l_settings)});
    return true;
}

static int removeRulesFrom(const QString &f_action, const QString &f_rule, QVector<AreaRule> &f_rules)
{
    return int(f_rules.removeIf([&](const AreaRule &f_attached) { return f_attached.action == f_action && (f_rule.isEmpty() || f_attached.rule == f_rule); }));
}

void RuleCommands::cmdRules(CommandContext &f_context)
{
    const Area *l_area = f_context.area();
    const Floor *l_floor = m_world.floorById(m_world.floorIdForArea(f_context.areaId()));
    if (!l_area || !l_floor) {
        return;
    }

    QStringList l_entries{"=== Rules in " + f_context.areaName() + " ==="};
    const auto l_list = [&](const AreaRule &f_rule, const QString &f_scope) {
        const QString l_step = m_rules.knows(f_rule.rule) ? stepName(m_rules.stepOf(f_rule.rule)) : QStringLiteral("missing");
        l_entries.append(f_rule.action + " [" + l_step + "] " + f_rule.rule + " (" + f_scope + ", " + f_rule.owner_id + ")");
    };
    QSet<QString> l_replaced;
    for (const AreaRule &l_rule : l_area->rules()) {
        l_list(l_rule, QStringLiteral("area"));
        l_replaced.insert(l_rule.action + QLatin1Char(' ') + l_rule.rule);
    }
    for (const AreaRule &l_rule : l_floor->rules) {
        if (!l_replaced.contains(l_rule.action + QLatin1Char(' ') + l_rule.rule)) {
            l_list(l_rule, QStringLiteral("floor"));
        }
    }
    if (l_entries.size() == 1) {
        l_entries.append("No rules apply here.");
    }
    f_context.reply(l_entries.join("\n"));
}

void RuleCommands::cmdRuleTypes(CommandContext &f_context)
{
    QStringList l_rules;
    const QStringList l_names = m_rules.names();
    for (const QString &l_name : l_names) {
        l_rules.append(l_name + " (" + stepName(m_rules.stepOf(l_name)) + ")");
    }
    f_context.reply("=== Rules ===\n" + l_rules.join("\n") +
                    "\n=== Actions they work for ===\n" + m_actions.names().join(", ") +
                    "\n=== Events, only for \"done\" ===\n" + Events::names().join(", "));
}

void RuleCommands::cmdAddRule(CommandContext &f_context)
{
    akashi::Area *l_area = f_context.area();
    if (!l_area) {
        return;
    }
    const QString l_action = f_context.argument(0);
    const QString l_rule = f_context.argument(1);
    if (addRuleTo(f_context, l_action, l_rule, f_context.arguments().mid(2), l_area->rules())) {
        f_context.reply("Added " + l_rule + " to " + l_action + " in this area.");
        logRuleChange(f_context, QStringLiteral("addrule"), "attached " + l_rule + " to " + l_action + " in area " + f_context.areaName());
    }
}

void RuleCommands::cmdRemoveRule(CommandContext &f_context)
{
    akashi::Area *l_area = f_context.area();
    if (!l_area) {
        return;
    }
    const QString l_action = f_context.argument(0);
    const QString l_rule = f_context.argument(1);
    const int l_removed = removeRulesFrom(l_action, l_rule, l_area->rules());
    f_context.reply(l_removed > 0
                        ? "Removed " + QString::number(l_removed) + " rule(s) from this area."
                        : "This area has no matching rules. Floor rules are removed with /floorrule.");
    if (l_removed > 0) {
        const QString l_what = l_rule.isEmpty() ? l_action : l_action + " " + l_rule;
        logRuleChange(f_context, QStringLiteral("removerule"), "removed " + QString::number(l_removed) + " " + l_what + " rule(s) from area " + f_context.areaName());
    }
}

void RuleCommands::cmdFloorRule(CommandContext &f_context)
{
    Floor *l_floor = m_world.floorById(m_world.floorIdForArea(f_context.areaId()));
    if (!l_floor) {
        return;
    }
    const QString l_mode = f_context.argument(0);
    const QString l_action = f_context.argument(1);
    const QString l_rule = f_context.argument(2);
    if (l_mode == QStringLiteral("add")) {
        if (l_rule.isEmpty()) {
            f_context.reply("Usage: /floorrule add <action> <rule> [key=value ...]");
            return;
        }
        if (addRuleTo(f_context, l_action, l_rule, f_context.arguments().mid(3), l_floor->rules)) {
            f_context.reply("Added " + l_rule + " to " + l_action + " on floor " + l_floor->name + ".");
            logRuleChange(f_context, QStringLiteral("floorrule"), "attached " + l_rule + " to " + l_action + " on floor " + l_floor->name);
        }
    }
    else if (l_mode == QStringLiteral("remove")) {
        const int l_removed = removeRulesFrom(l_action, l_rule, l_floor->rules);
        f_context.reply(l_removed > 0
                            ? "Removed " + QString::number(l_removed) + " rule(s) from floor " + l_floor->name + "."
                            : "This floor has no matching rules.");
        if (l_removed > 0) {
            const QString l_what = l_rule.isEmpty() ? l_action : l_action + " " + l_rule;
            logRuleChange(f_context, QStringLiteral("floorrule"), "removed " + QString::number(l_removed) + " " + l_what + " rule(s) from floor " + l_floor->name);
        }
    }
    else {
        f_context.reply("Usage: /floorrule <add|remove> <action> [rule] [key=value ...]");
    }
}

void RuleCommands::cmdReloadRules(CommandContext &f_context)
{
    m_world_editor.reloadRules();
    m_permission_setup.applyConfigGrants();
    f_context.reply("Reapplied the rule and grant declarations from areas.json.");
    logRuleChange(f_context, QStringLiteral("reloadrules"), QStringLiteral("reapplied the rule and grant declarations from areas.json"));
}

void RuleCommands::registerIn(CommandRegistry &f_registry)
{
    const Argument l_action = Argument::text("action").from("action").meaning("an action or event, see /ruletypes");
    const Argument l_rule = Argument::text("rule").from("rule").meaning("a rule, see /ruletypes");
    const Argument l_maybe_rule = Argument(l_rule).orNothing();
    const Argument l_settings = Argument::rest("settings").meaning("settings of the rule like message=Quiet now").orNothing();

    f_registry.registerCommand(
        {.name = QStringLiteral("rules"), .permissions = {akashi::permission::info_rules}, .description = QStringLiteral("Lists the rules active in this area, floor rules included.")},
        std::bind_front(&RuleCommands::cmdRules, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("ruletypes"), .permissions = {akashi::permission::info_ruletypes}, .description = QStringLiteral("Lists the rules for /addrule, and the actions and events that they work for.")},
        std::bind_front(&RuleCommands::cmdRuleTypes, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("addrule"), .permissions = {akashi::permission::modify_rules}, .description = QStringLiteral("Attaches a rule to an action or event in this area."), .arguments = {l_action, l_rule, l_settings}},
        std::bind_front(&RuleCommands::cmdAddRule, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("removerule"), .permissions = {akashi::permission::modify_rules}, .description = QStringLiteral("Removes this area's rules for an action or event."), .arguments = {l_action, l_maybe_rule}},
        std::bind_front(&RuleCommands::cmdRemoveRule, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("floorrule"), .permissions = {akashi::permission::modify_floors}, .description = QStringLiteral("Adds or removes a rule on this floor."), .arguments = {Argument::choice("what", {"add", "remove"}), l_action, l_maybe_rule, l_settings}},
        std::bind_front(&RuleCommands::cmdFloorRule, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("reloadrules"), .permissions = {akashi::permission::modify_floors}, .description = QStringLiteral("Reapplies the rule declarations from areas.json.")},
        std::bind_front(&RuleCommands::cmdReloadRules, this), QStringLiteral("core"));
}

} // namespace akashi::commands
