#pragma once

#include <QString>
#include <QStringList>

#include <functional>

namespace akashi {

// What a login attempt carries to the active authentication system.
struct AuthRequest
{
    int client_session_id = -1;
    QString ipid;
    QStringList args;
};

// What the system decided. Granted carries the role, the moderator name
// and an optional welcome; Refused carries the reason; Challenge carries
// fields the server relays to the client verbatim for another round.
// Unavailable means no decision was possible, for example because an outside
// service does not answer; unlike Refused it is no failed attempt.
struct AuthOutcome
{
    enum class Kind
    {
        Granted,
        Refused,
        Challenge,
        Unavailable,
    };

    Kind kind = Kind::Refused;
    QString acl_role_id;
    QString moderator_name;
    QString message;
    QStringList challenge;
};

// One authentication system. The server resolves exactly one at launch,
// named by the config's auth setting, and never switches while running.
class Authenticator
{
  public:
    virtual ~Authenticator() = default;

    // The STABLE identifier the config names and clients are told. It must
    // never depend on configuration or runtime state.
    virtual QString systemId() const = 0;

    // Decides one login attempt. f_done fires exactly once, on the main
    // thread, synchronously or later. Destroying the Authenticator ends the
    // attempts it still has open; the server answers those itself.
    virtual void authenticate(const AuthRequest &f_request, std::function<void(const AuthOutcome &)> f_done) = 0;
};

} // namespace akashi
