#pragma once

#include <QString>
#include <QVector>

namespace akashi {
class CommandContext;
class CommandRegistry;
class LogService;
class PermissionSetup;
class RuleRegistry;
class World;
class WorldEditor;
struct AfterRuleEntry;
struct BeforeRuleEntry;
struct TransformRuleEntry;
}

namespace akashi::commands {

// The rules of an area and its floor.
class RuleCommands
{
  public:
    RuleCommands(World &f_world, WorldEditor &f_world_editor, PermissionSetup &f_permission_setup, const RuleRegistry &f_rules, LogService &f_log);

    // It has to live as long as the commands are used.
    void registerIn(CommandRegistry &f_registry);

  private:
    void cmdRules(CommandContext &f_context);
    void cmdRuleActions(CommandContext &f_context);
    void cmdAddRule(CommandContext &f_context);
    void cmdRemoveRule(CommandContext &f_context);
    void cmdFloorRule(CommandContext &f_context);
    void cmdReloadRules(CommandContext &f_context);

    void logRuleChange(CommandContext &f_context, const QString &f_command, const QString &f_description);
    bool addRuleTo(CommandContext &f_context, const QString &f_event, const QString &f_action, const QVariantMap &f_args, QVector<BeforeRuleEntry> &f_before, QVector<AfterRuleEntry> &f_after, QVector<TransformRuleEntry> &f_transforms);

    World &m_world;
    WorldEditor &m_world_editor;
    PermissionSetup &m_permission_setup;
    const RuleRegistry &m_rules;
    LogService &m_log;
};

} // namespace akashi::commands
