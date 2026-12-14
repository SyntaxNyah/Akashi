#include "core/login_setup.h"

#include "akashi/logging_categories.h"
#include "core/account_store.h"
#include "core/authenticator_registry.h"
#include "core/permission_registry.h"
#include "core/server_settings.h"
#include "settings/config_store.h"
#include "shared/crypto_helper.h"

#include <algorithm>

namespace akashi {

LoginSetup::LoginSetup(ServerSettings &f_settings, ConfigStore &f_config, AuthenticatorRegistry &f_logins, const AccountStore &f_accounts) :
    m_settings(f_settings),
    m_config(f_config),
    m_logins(f_logins),
    m_accounts(f_accounts)
{}

bool LoginSetup::choose()
{
    const QString l_system_id = configuredId();
    if (!m_logins.setActive(l_system_id)) {
        // Never fall back to a weaker system: an unresolvable id stops the
        // server before anybody can log in.
        qCCritical(akashiServer).noquote() << QStringLiteral("No authentication system named \"%1\" is registered; the server cannot start. Check the auth setting, or load the plugin that provides it.").arg(l_system_id);
        return false;
    }
    return true;
}

void LoginSetup::createFirstLogin()
{
    createRootAccount();
    createModeratorPassword();
}

void LoginSetup::warnAboutChange() const
{
    if (configuredId() != m_logins.activeId()) {
        qCWarning(akashiServer).noquote() << QStringLiteral("The auth setting now names \"%1\", but auth system changes take effect on restart; the server keeps running \"%2\".").arg(configuredId(), m_logins.activeId());
    }
}

QString LoginSetup::configuredId() const
{
    const QString l_configured = m_settings.auth().trimmed();
    if (l_configured.compare(QLatin1String("simple"), Qt::CaseInsensitive) == 0) {
        return QStringLiteral("password");
    }
    if (l_configured.compare(QLatin1String("advanced"), Qt::CaseInsensitive) == 0) {
        return QStringLiteral("username");
    }
    return l_configured;
}

QString LoginSetup::makePassword() const
{
    // Hex-spelled random secret as long as the configured minimum password
    // length demands, floored at the setting's own default for the
    // degenerate zero case.
    const int l_length = std::max(m_settings.pass_min_length(), 8);
    return QString::fromLatin1(CryptoHelper::randbytes((l_length + 1) / 2).toHex()).left(l_length);
}

void LoginSetup::createRootAccount()
{
    if (m_logins.activeId() != QStringLiteral("username")) {
        return;
    }
    if (m_accounts.find(QStringLiteral("root"))) {
        return;
    }

    const QString l_password = makePassword();
    if (!m_accounts.create(QStringLiteral("root"), l_password, AclRolesHandler::SUPER_ID)) {
        qCCritical(akashiServer) << "Unable to create the root account; see the database log.";
        return;
    }

    // Console only - this banner must never route through the LogService,
    // so the password cannot land in a log file.
    qCInfo(akashiServer).noquote() << QStringLiteral(
                                          "\n==================================================================\n"
                                          "  No root account existed, so one was created.\n"
                                          "  Username: root\n"
                                          "  Password: %1\n"
                                          "  Log in with /login root <password> and change the password in\n"
                                          "  the console's authentication menu or with /changepass.\n"
                                          "  This password is shown once and never logged.\n"
                                          "==================================================================")
                                          .arg(l_password);
}

void LoginSetup::createModeratorPassword()
{
    if (m_logins.activeId() != QStringLiteral("password")) {
        return;
    }
    if (!m_settings.modpass().isEmpty()) {
        return;
    }

    // The same ConfigStore write path as the console menu's modpass item:
    // live immediately, persisted to config.json.
    const QString l_modpass = makePassword();
    m_settings.modpass.set(l_modpass);
    m_config.settings(QStringLiteral("config"))->sync();

    // Console only - this banner must never route through the LogService,
    // so the modpass cannot land in a log file.
    qCInfo(akashiServer).noquote() << QStringLiteral(
                                          "\n==================================================================\n"
                                          "  No modpass was set, so one was generated.\n"
                                          "  Modpass: %1\n"
                                          "  Log in with /login and change it in the console's\n"
                                          "  authentication menu; it is stored in config.json.\n"
                                          "==================================================================")
                                          .arg(l_modpass);
}

} // namespace akashi
