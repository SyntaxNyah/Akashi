#pragma once

#include "akashi_core_export.h"

#include <QStringList>

class ServerSettings;

namespace akashi {

struct AuthOutcome;
class AuthThrottle;
class AuthenticatorRegistry;
class ClientIdentity;
class ClientPerson;
class Log;

// Logs people in. Every way to do it ends here: the AUTH packet, and the
// password that is typed after /login.
class AKASHI_CORE_EXPORT ClientLogin
{
  public:
    ClientLogin(AuthenticatorRegistry &f_authenticators, AuthThrottle &f_throttle, Log &f_log, const ServerSettings &f_settings);

    // Refuses somebody who is logged in or failed too often. The answer can
    // take a while; it is dropped when the person is gone by then.
    void authenticate(ClientPerson &f_person, const QStringList &f_values) const;

    // What somebody typed after /login. Ends the login prompt.
    void answerPrompt(ClientIdentity &f_identity, const QString &f_text) const;

  private:
    void onOutcome(ClientPerson &f_person, const AuthOutcome &f_outcome) const;

    AuthenticatorRegistry &m_authenticators;
    AuthThrottle &m_throttle;
    Log &m_log;
    const ServerSettings &m_settings;
};

} // namespace akashi
