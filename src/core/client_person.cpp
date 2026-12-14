#include "core/client_person.h"

#include "akashi/sanctions.h"

#include <algorithm>

namespace akashi {

ClientPerson::ClientPerson(int f_session_id, const PacketInterceptors *f_interceptors, QObject *parent) :
    QObject(parent),
    outbox(f_session_id, f_interceptors),
    m_session_id(f_session_id)
{}

void ClientPerson::advanceStage(Stage f_stage) { m_stage = std::max(m_stage, f_stage); }

void ClientPerson::setHwid(const QString &f_hwid)
{
    hwid = f_hwid;
    Q_EMIT identityKnown();
}

void ClientPerson::setAuthenticated(bool f_is_authenticated)
{
    m_is_authenticated = f_is_authenticated;
    Q_EMIT permissionsChanged();
}

void ClientPerson::setAclRoleId(const QString &f_role_id)
{
    m_acl_role_id = f_role_id;
    Q_EMIT permissionsChanged();
}

void ClientPerson::setSanction(const QString &f_id, bool f_active)
{
    if (f_active) {
        m_sanctions.insert(f_id);
    }
    else {
        m_sanctions.remove(f_id);
    }
    Q_EMIT permissionsChanged();
}

bool ClientPerson::mayPlay(int f_character_id) const { return !hasSanction(sanction::charcurse) || charcurse_list.contains(f_character_id); }

void ClientPerson::setAfk(bool f_is_afk)
{
    m_is_afk = f_is_afk;
    Q_EMIT afkChanged(f_is_afk);
}

} // namespace akashi
