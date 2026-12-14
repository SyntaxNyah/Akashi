#include "core/client_login.h"

#include "akashi/authenticator.h"
#include "akashi/log_event.h"
#include "core/auth_throttle.h"
#include "core/authenticator_registry.h"
#include "core/client_identity.h"
#include "core/client_person.h"
#include "core/server_message.h"
#include "log/log.h"
#include "protocol/ao2/moderation.h"
#include "world/area.h"

#include <QPointer>

namespace akashi {

ClientLogin::ClientLogin(AuthenticatorRegistry &f_authenticators, AuthThrottle &f_throttle, Log &f_log, const ServerSettings &f_settings) :
    m_authenticators(f_authenticators),
    m_throttle(f_throttle),
    m_log(f_log),
    m_settings(f_settings)
{}

void ClientLogin::answerPrompt(ClientIdentity &f_identity, const QString &f_text) const
{
    ClientPerson &l_person = f_identity.person();
    // /login refuses to open the prompt for any system but these two.
    if (m_authenticators.activeId() == QStringLiteral("username")) {
        const QStringList l_login = f_text.split(" ");
        if (l_login.size() < 2) {
            f_identity.sendServerMessage("You must specify a username and a password");
        }
        else {
            authenticate(l_person, {l_login[0], l_login[1]});
        }
    }
    else {
        authenticate(l_person, {f_text});
    }
    f_identity.sendServerMessage("Exiting login prompt.");
    l_person.is_in_login_prompt = false;
}

void ClientLogin::authenticate(ClientPerson &f_person, const QStringList &f_values) const
{
    if (f_person.isAuthenticated()) {
        f_person.active_identity->sendServerMessage("You are already logged in!");
        return;
    }
    if (m_throttle.isLockedOut(f_person.ipid)) {
        f_person.active_identity->sendServerMessage("Too many failed login attempts. Try again in " + QString::number(m_throttle.remainingLockoutSeconds(f_person.ipid)) + " seconds.");
        return;
    }
    m_authenticators.authenticate({f_person.sessionId(), f_person.ipid, f_values}, [this, l_person = QPointer<ClientPerson>(&f_person)](const AuthOutcome &f_outcome) {
        if (l_person) {
            onOutcome(*l_person, f_outcome);
        }
    });
}

void ClientLogin::onOutcome(ClientPerson &f_person, const AuthOutcome &f_outcome) const
{
    // The login is the same for all players of the connection.
    const auto l_answer = [&](const QString &f_result) {
        f_person.write(ao2::LoginToClient{.result = f_result}.write());
        if (!f_outcome.message.isEmpty()) {
            f_person.write(serverMessage(m_settings, f_outcome.message));
        }
    };
    switch (f_outcome.kind) {
    case AuthOutcome::Kind::Granted:
        f_person.moderator_name = f_outcome.moderator_name;
        f_person.setAclRoleId(f_outcome.acl_role_id);
        f_person.setAuthenticated(true);
        l_answer(QStringLiteral("1"));
        m_throttle.recordSuccess(f_person.ipid);
        break;
    case AuthOutcome::Kind::Refused:
        l_answer(QStringLiteral("0"));
        m_throttle.recordFailure(f_person.ipid);
        break;
    case AuthOutcome::Kind::Challenge:
        // For systems that ask more than once. Nothing is decided yet, so
        // there is nothing to count or to log.
        f_person.write(ao2::LoginToClient{.result = QStringLiteral("challenge"), .values = f_outcome.challenge}.write());
        return;
    case AuthOutcome::Kind::Unavailable:
        // Nobody decided anything, so this is no failed attempt.
        f_person.write(ao2::LoginToClient{.result = QStringLiteral("0")}.write());
        f_person.write(serverMessage(m_settings, f_outcome.message));
        return;
    }

    const ClientIdentity &l_identity = *f_person.active_identity;
    m_log.add(LogEvent{.type = log_type::Login,
                       .area = l_identity.area()->name(),
                       .char_name = l_identity.character() + " " + l_identity.showname(),
                       .ooc_name = l_identity.oocName(),
                       .ipid = f_person.ipid,
                       .moderator = f_outcome.moderator_name.isEmpty() ? QStringLiteral("Moderator") : f_outcome.moderator_name,
                       .success = f_person.isAuthenticated()});
}

} // namespace akashi
