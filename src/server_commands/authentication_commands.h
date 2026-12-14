#pragma once

#include <QString>

class ServerSettings;

namespace akashi {
class AccountStore;
class AclRolesHandler;
class AuthenticatorRegistry;
class CommandContext;
class CommandRegistry;
}

namespace akashi::commands {

// True when the password satisfies the owner-configured requirements.
bool passwordMeetsRequirements(const ServerSettings &f_settings, const QString &f_username, const QString &f_password);

// Logging in, and the accounts of moderators.
class AuthenticationCommands
{
  public:
    AuthenticationCommands(const AuthenticatorRegistry &f_authenticators, const AccountStore &f_accounts, AclRolesHandler &f_roles, const ServerSettings &f_settings);

    // It has to live as long as the commands are used.
    void registerIn(CommandRegistry &f_registry);

  private:
    void cmdLogin(CommandContext &f_context);
    void cmdAddUser(CommandContext &f_context);
    void cmdRemoveUser(CommandContext &f_context);
    void cmdListPermsSelf(CommandContext &f_context);
    void cmdListPermsUser(CommandContext &f_context);
    void cmdSetPerms(CommandContext &f_context);
    void cmdRemovePerms(CommandContext &f_context);
    void cmdListUsers(CommandContext &f_context);
    void cmdChangePassSelf(CommandContext &f_context);
    void cmdChangePassUser(CommandContext &f_context);

    void changePassword(CommandContext &f_context, const QString &f_username, const QString &f_password);

    const AuthenticatorRegistry &m_authenticators;
    const AccountStore &m_accounts;
    AclRolesHandler &m_roles;
    const ServerSettings &m_settings;
};

} // namespace akashi::commands
