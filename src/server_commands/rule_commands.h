#pragma once

#include <QString>
#include <QVector>

namespace akashi {
class Actions;
class CommandContext;
class CommandRegistry;
class LogService;
class PermissionSetup;
class RuleRegistry;
class World;
class WorldEditor;
struct AreaRule;
}

namespace akashi::commands {

// The rules of an area and its floor.
class RuleCommands
{
  public:
    RuleCommands(World &f_world, WorldEditor &f_world_editor, PermissionSetup &f_permission_setup, const RuleRegistry &f_rules, const Actions &f_actions, LogService &f_log);

    // It has to live as long as the commands are used.
    void registerIn(CommandRegistry &f_registry);

  private:
    void cmdRules(CommandContext &f_context);
    void cmdRuleTypes(CommandContext &f_context);
    void cmdAddRule(CommandContext &f_context);
    void cmdRemoveRule(CommandContext &f_context);
    void cmdFloorRule(CommandContext &f_context);
    void cmdReloadRules(CommandContext &f_context);

    void logRuleChange(CommandContext &f_context, const QString &f_command, const QString &f_description);
    // False and an answer when the rule cannot be attached there.
    bool addRuleTo(CommandContext &f_context, const QString &f_action, const QString &f_rule, const QStringList &f_settings, QVector<AreaRule> &f_rules);

    World &m_world;
    WorldEditor &m_world_editor;
    PermissionSetup &m_permission_setup;
    const RuleRegistry &m_rules;
    const Actions &m_actions;
    LogService &m_log;
};

} // namespace akashi::commands
