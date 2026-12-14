#pragma once

#include <QString>

class ServerSettings;

namespace akashi {

class AccountStore;
class AuthenticatorRegistry;
class ConfigStore;

// Picks the way to log in when the server starts, and makes sure that somebody
// can: without a moderator password or a root account it creates one.
class LoginSetup
{
  public:
    LoginSetup(ServerSettings &f_settings, ConfigStore &f_config, AuthenticatorRegistry &f_logins, const AccountStore &f_accounts);

    // False when nothing provides the way that the config asks for.
    bool choose();
    void createFirstLogin();
    // The way to log in stays the same until the server is started again.
    void warnAboutChange() const;

  private:
    QString configuredId() const;
    QString makePassword() const;
    void createRootAccount();
    void createModeratorPassword();

    ServerSettings &m_settings;
    ConfigStore &m_config;
    AuthenticatorRegistry &m_logins;
    const AccountStore &m_accounts;
};

} // namespace akashi
