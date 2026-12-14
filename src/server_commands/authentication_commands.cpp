#include "server_commands/authentication_commands.h"

#include "akashi/command_context.h"
#include "akashi/command_spec.h"
#include "akashi/permissions.h"
#include "commands/command_registry.h"
#include "core/account_store.h"
#include "core/authenticator_registry.h"
#include "core/client_identity.h"
#include "core/client_person.h"
#include "core/permission_registry.h"
#include "core/server_settings.h"
#include "protocol/ao2/moderation.h"

#include <QRegularExpression>
#include <QSet>

#include <functional>

namespace akashi::commands {

AuthenticationCommands::AuthenticationCommands(const AuthenticatorRegistry &f_authenticators, const AccountStore &f_accounts, AclRolesHandler &f_roles, const ServerSettings &f_settings) :
    m_authenticators(f_authenticators),
    m_accounts(f_accounts),
    m_roles(f_roles),
    m_settings(f_settings)
{}

static QString decodeMessage(const QString &f_message)
{
    return QString(f_message)
        .replace("<num>", "#")
        .replace("<percent>", "%")
        .replace("<dollar>", "$")
        .replace("<and>", "&");
}

bool passwordMeetsRequirements(const ServerSettings &f_settings, const QString &f_username, const QString &f_password)
{
    if (!f_settings.password_requirements())
        return true;

    if (f_settings.pass_min_length() > f_password.size())
        return false;

    if (f_settings.pass_max_length() < f_password.size() && f_settings.pass_max_length() != 0)
        return false;

    if (f_settings.pass_required_mix_case()) {
        if (f_password.toLower() == f_password)
            return false;
        if (f_password.toUpper() == f_password)
            return false;
    }

    if (f_settings.pass_required_numbers()) {
        static const QRegularExpression s_numbers(QStringLiteral("[0123456789]"));
        QRegularExpressionMatch l_match = s_numbers.match(f_password);
        if (!l_match.hasMatch())
            return false;
    }

    if (f_settings.pass_required_special()) {
        static const QRegularExpression s_special(QStringLiteral("[~!@#$%^&*_\\-+=`|\\\\(){}\\[\\]:;\"'<>,.?/]"));
        QRegularExpressionMatch l_match = s_special.match(f_password);
        if (!l_match.hasMatch())
            return false;
    }

    if (!f_settings.pass_can_contain_username()) {
        if (f_password.contains(f_username))
            return false;
    }

    return true;
}

// The command-facing form: OOC packets escape special characters, so the
// password is decoded before the checks.
static bool checkPasswordRequirements(const ServerSettings &f_settings, const QString &f_username, const QString &f_password)
{
    return passwordMeetsRequirements(f_settings, f_username, decodeMessage(f_password));
}

void AuthenticationCommands::cmdLogin(CommandContext &f_context)
{
    if (f_context.isAuthenticated()) {
        f_context.reply("You are already logged in!");
        return;
    }

    const QString l_system_id = m_authenticators.activeId();
    if (l_system_id == QStringLiteral("password")) {
        if (m_settings.modpass().isEmpty()) {
            f_context.reply("No modpass is set. Please set a modpass before logging in.");
            return;
        }
        f_context.reply("Entering login prompt.\nPlease enter the server modpass.");
        f_context.setInLoginPrompt(true);
        return;
    }
    if (l_system_id == QStringLiteral("username")) {
        f_context.reply("Entering login prompt.\nPlease enter your username and password.");
        f_context.setInLoginPrompt(true);
        return;
    }

    // The prompt only speaks the core dialects; other systems log in
    // through the AUTH packet.
    f_context.reply("This server uses " + l_system_id + " authentication.");
}

void AuthenticationCommands::cmdAddUser(CommandContext &f_context)
{
    if (!checkPasswordRequirements(m_settings, f_context.argument(0), f_context.argument(1))) {
        f_context.reply("Password does not meet server requirements.");
        return;
    }

    if (m_accounts.create(f_context.argument(0), f_context.argument(1), AclRolesHandler::NONE_ID))
        f_context.reply("Created user " + f_context.argument(0) + ".\nUse /setperms to modify their permissions.");
    else
        f_context.reply("Unable to create user " + f_context.argument(0) + ".\nDoes a user with that name already exist?");
}

void AuthenticationCommands::cmdRemoveUser(CommandContext &f_context)
{
    if (m_accounts.remove(f_context.argument(0)))
        f_context.reply("Successfully removed user " + f_context.argument(0) + ".");
    else
        f_context.reply("Unable to remove user " + f_context.argument(0) + ".\nDoes it exist?");
}

static void replyRolePermissions(CommandContext &f_context, const QString &f_header, const AclRole &f_role)
{
    QStringList l_message{f_header};

    const QSet<QString> &l_permissions = f_role.permissions();
    if (l_permissions.isEmpty()) {
        l_message.append("NONE");
    }
    else if (f_role.canPerform(permission::super)) {
        l_message.append("SUPER (Be careful! This grants the user all permissions.)");
    }
    else {
        QStringList l_sorted(l_permissions.begin(), l_permissions.end());
        l_sorted.sort();
        l_message.append(l_sorted);
    }

    f_context.reply(l_message.join("\n"));
}

void AuthenticationCommands::cmdListPermsSelf(CommandContext &f_context)
{
    const AclRole l_role = m_roles.roleById(f_context.aclRoleId());
    replyRolePermissions(f_context, "You have been given the following permissions:", l_role);
}

void AuthenticationCommands::cmdListPermsUser(CommandContext &f_context)
{
    const QString l_username = f_context.argument(0);
    const QString l_acl_id = m_accounts.role(l_username);
    if (l_acl_id.isEmpty()) {
        f_context.reply(l_username + " wasn't found!");
        return;
    }

    const AclRole l_role = m_roles.roleById(l_acl_id);
    replyRolePermissions(f_context, "User " + l_username + " has the following permissions:", l_role);
}

void AuthenticationCommands::cmdSetPerms(CommandContext &f_context)
{
    const QString l_target_acl = f_context.argument(1);
    if (!m_roles.roleExists(l_target_acl)) {
        f_context.reply("That role doesn't exist!");
        return;
    }

    // Handing out SUPER is the spec-declared escalation.
    if (l_target_acl == AclRolesHandler::SUPER_ID && !f_context.canPerform(f_context.escalatesTo())) {
        f_context.reply("You aren't allowed to set that role!");
        return;
    }

    const QString l_target_username = f_context.argument(0);
    if (l_target_username == "root") {
        f_context.reply("You can't change root's role!");
        return;
    }

    if (m_accounts.setRole(l_target_username, l_target_acl))
        f_context.reply("Successfully applied role " + l_target_acl + " to user " + l_target_username);
    else
        f_context.reply(l_target_username + " wasn't found!");
}

void AuthenticationCommands::cmdRemovePerms(CommandContext &f_context)
{
    const QString l_username = f_context.argument(0);
    if (l_username == "root") {
        f_context.reply("You can't change root's role!");
        return;
    }

    if (m_accounts.setRole(l_username, AclRolesHandler::NONE_ID))
        f_context.reply("Successfully applied role " + AclRolesHandler::NONE_ID + " to user " + l_username);
    else
        f_context.reply(l_username + " wasn't found!");
}

void AuthenticationCommands::cmdListUsers(CommandContext &f_context)
{
    QStringList l_users = m_accounts.names();
    f_context.reply("All users:\n" + l_users.join("\n"));
}

static void cmdLogout(CommandContext &f_context)
{
    if (!f_context.isAuthenticated()) {
        f_context.reply("You are not logged in!");
        return;
    }

    f_context.setAuthenticated(false);
    f_context.setAclRoleId(QString());
    f_context.setModeratorName(QString());
    f_context.identity().person().write(ao2::LoginToClient{.result = QStringLiteral("-1")}.write());
    f_context.reply("Logged out.");
}

void AuthenticationCommands::changePassword(CommandContext &f_context, const QString &f_username, const QString &f_password)
{
    if (!checkPasswordRequirements(m_settings, f_username, f_password)) {
        f_context.reply("Password does not meet server requirements.");
        return;
    }

    if (m_accounts.setPassword(f_username, f_password))
        f_context.reply("Successfully changed password.");
    else
        f_context.reply("There was an error changing the password. Please check that the user exists.");
}

void AuthenticationCommands::cmdChangePassSelf(CommandContext &f_context)
{
    if (f_context.moderatorName().isEmpty()) {
        f_context.reply("You do not have permission to use that command. You must be logged in.");
        return;
    }
    changePassword(f_context, f_context.moderatorName(), f_context.argument(0));
}

void AuthenticationCommands::cmdChangePassUser(CommandContext &f_context)
{
    changePassword(f_context, f_context.argument(1), f_context.argument(0));
}

void AuthenticationCommands::registerIn(CommandRegistry &f_registry)
{
    f_registry.registerCommand(
        {.name = QStringLiteral("login"), .permissions = {akashi::permission::user}, .description = QStringLiteral("Begins the login process.")},
        std::bind_front(&AuthenticationCommands::cmdLogin, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("adduser"), .permissions = {akashi::permission::modify_users}, .description = QStringLiteral("Creates a new user with the given credentials."), .arguments = {Argument::text("username"), Argument::text("password").secret()}},
        std::bind_front(&AuthenticationCommands::cmdAddUser, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("removeuser"), .permissions = {akashi::permission::modify_users}, .description = QStringLiteral("Removes the user with the given name."), .arguments = {Argument::text("username").from("account")}},
        std::bind_front(&AuthenticationCommands::cmdRemoveUser, this), QStringLiteral("core"));

    CommandSpec l_listperms;
    l_listperms.name = QStringLiteral("listperms");
    l_listperms.usage = QStringLiteral("/listperms [username]");
    l_listperms.description = QStringLiteral("Lists your permissions, or the permissions of the given user.");
    l_listperms.variants = {
        {QStringLiteral("own"), 0, 0, {akashi::permission::user}, QStringLiteral("/listperms"), QStringLiteral("Lists your permissions."), std::bind_front(&AuthenticationCommands::cmdListPermsSelf, this)},
        {QStringLiteral("user"), 1, -1, {akashi::permission::modify_users}, QStringLiteral("/listperms <username>"), QStringLiteral("Lists the given user's permissions."), std::bind_front(&AuthenticationCommands::cmdListPermsUser, this)},
    };
    f_registry.registerCommand(l_listperms, QStringLiteral("core"));

    {
        CommandSpec l_setperms;
        l_setperms.name = QStringLiteral("setperms");
        l_setperms.permissions = {akashi::permission::modify_users};
        l_setperms.arguments = {Argument::text("username").from("account"), Argument::text("role").from("role")};
        l_setperms.description = QStringLiteral("Sets the role of the given user.");
        l_setperms.escalates_to = akashi::permission::super;
        l_setperms.escalates_when = QStringLiteral("assigning the SUPER role");
        f_registry.registerCommand(l_setperms, std::bind_front(&AuthenticationCommands::cmdSetPerms, this), QStringLiteral("core"));
    }

    f_registry.registerCommand(
        {.name = QStringLiteral("removeperms"), .permissions = {akashi::permission::modify_users}, .description = QStringLiteral("Removes all permissions from the given user."), .arguments = {Argument::text("username").from("account")}},
        std::bind_front(&AuthenticationCommands::cmdRemovePerms, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("listusers"), .permissions = {akashi::permission::modify_users}, .description = QStringLiteral("Lists all users in the database.")},
        std::bind_front(&AuthenticationCommands::cmdListUsers, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("logout"), .permissions = {akashi::permission::user}, .description = QStringLiteral("Logs you out.")},
        cmdLogout, QStringLiteral("core"));

    CommandSpec l_changepass;
    l_changepass.name = QStringLiteral("changepass");
    l_changepass.usage = QStringLiteral("/changepass <password> [username]");
    l_changepass.description = QStringLiteral("Changes your password, or another user's password if you have super permissions.");
    l_changepass.variants = {
        {.id = QStringLiteral("own"), .permissions = {akashi::permission::user}, .description = QStringLiteral("Changes your password."), .handler = std::bind_front(&AuthenticationCommands::cmdChangePassSelf, this), .arguments = {Argument::text("password").secret()}},
        {.id = QStringLiteral("user"), .permissions = {akashi::permission::super}, .description = QStringLiteral("Changes another user's password."), .handler = std::bind_front(&AuthenticationCommands::cmdChangePassUser, this), .arguments = {Argument::text("password").secret(), Argument::text("username").from("account")}},
    };
    f_registry.registerCommand(l_changepass, QStringLiteral("core"));
}

} // namespace akashi::commands
