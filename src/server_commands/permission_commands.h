#pragma once

#include <QString>

namespace akashi {
class AclRolesHandler;
class ClientIdentity;
class CommandContext;
class CommandRegistry;
class PermissionRegistry;
class PermissionSetup;
class PlayerDirectory;
class World;
struct Contribution;
}

namespace akashi::commands {

// Who may do what, and why.
class PermissionCommands
{
  public:
    PermissionCommands(const PlayerDirectory &f_players, World &f_world, AclRolesHandler &f_roles, const CommandRegistry &f_commands, PermissionRegistry &f_permissions, PermissionSetup &f_permission_setup);

    // It has to live as long as the commands are used.
    void registerIn(CommandRegistry &f_registry);

  private:
    void cmdWhy(CommandContext &f_context);
    void cmdDumpGrants(CommandContext &f_context);
    void cmdPermitSaving(CommandContext &f_context);

    QString describeContribution(CommandContext &f_context, const akashi::Contribution &f_contribution);
    QString whyLine(CommandContext &f_context, const ClientIdentity *f_subject, const QString &f_permission);

    const PlayerDirectory &m_players;
    World &m_world;
    AclRolesHandler &m_roles;
    const CommandRegistry &m_commands;
    PermissionRegistry &m_permissions;
    PermissionSetup &m_permission_setup;
};

} // namespace akashi::commands
