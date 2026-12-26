#include "core/client_identity.h"

#include "akashi/permissions.h"
#include "core/authenticator_registry.h"
#include "core/character_list.h"
#include "core/client_person.h"
#include "core/permission_registry.h"
#include "core/server_message.h"
#include "world/area.h"
#include "world/world.h"

#include <QDateTime>

namespace akashi {

ClientIdentity::ClientIdentity(int f_id, ClientPerson &f_person, const Parts &f_parts) :
    QObject(&f_person),
    m_id(f_id),
    m_person(f_person),
    m_parts(f_parts)
{
    connect(&m_person, &ClientPerson::afkChanged, this, &ClientIdentity::showAfk);
}

ClientIdentity &ClientIdentity::addAnother(int f_id) const
{
    m_person.identities.append(new ClientIdentity(f_id, m_person, m_parts));
    return *m_person.identities.last();
}

void ClientIdentity::showAfk(bool f_is_afk)
{
    static const QString s_mark = QStringLiteral(" [AFK]");
    QString l_name = m_showname;
    if (l_name.endsWith(s_mark)) {
        l_name.chop(s_mark.size());
    }
    setShowname(f_is_afk ? l_name + s_mark : l_name);
}

Actor ClientIdentity::actor() const
{
    return {.client_session_id = m_person.sessionId(),
            .client_identity_id = m_id,
            .character_id = m_parts.characters->idOf(m_character),
            .character = m_character,
            .showname = m_showname,
            .ooc_name = m_ooc_name,
            .ipid = m_person.ipid};
}

void ClientIdentity::sendPacket(const Packet &f_packet)
{
    Packet l_packet = f_packet;
    if (m_person.identities.size() > 1) {
        l_packet.setPlayer(m_id);
    }
    m_person.write(l_packet);
}

void ClientIdentity::sendServerMessage(const QString &f_message) { sendPacket(serverMessage(*m_parts.settings, f_message)); }
Area *ClientIdentity::area() const { return m_parts.world->areaById(m_area_id); }

void ClientIdentity::setOocName(const QString &f_name)
{
    if (f_name != m_ooc_name) {
        m_ooc_name = f_name;
        Q_EMIT nameChanged(m_ooc_name);
    }
}

void ClientIdentity::setCharacter(const QString &f_character)
{
    if (f_character != m_character) {
        m_character = f_character;
        Q_EMIT characterChanged(m_character);
    }
}

void ClientIdentity::setShowname(const QString &f_showname)
{
    if (f_showname != m_showname) {
        m_showname = f_showname;
        Q_EMIT shownameChanged(m_showname);
    }
}

void ClientIdentity::setAreaId(int f_area_id)
{
    if (f_area_id != m_area_id) {
        m_area_id = f_area_id;
        Q_EMIT areaIdChanged(m_area_id);
    }
}

ClientIdentity::State ClientIdentity::state() const
{
    return {area(), m_character, char_id, spectator, m_showname, iniswap, pos, offset, flipping, next_offset, next_flipping, emote, look, pairing_with, last_message};
}

void ClientIdentity::restore(const State &f_state)
{
    Area *l_now = area();
    Area *l_before = f_state.area && m_parts.world->areaById(f_state.area->id()) == f_state.area ? f_state.area.data() : l_now;
    if (l_now != l_before || m_character != f_state.character) {
        if (l_now->identities().contains(m_id)) {
            l_now->leave(m_parts.characters->idOf(m_character), m_id);
            l_before->enter(m_parts.characters->idOf(f_state.character), m_id);
        }
        setCharacter(f_state.character);
        setAreaId(l_before->id());
    }
    char_id = f_state.char_id;
    spectator = f_state.spectator;
    setShowname(f_state.showname);
    iniswap = f_state.iniswap;
    pos = f_state.pos;
    offset = f_state.offset;
    flipping = f_state.flipping;
    next_offset = f_state.next_offset;
    next_flipping = f_state.next_flipping;
    emote = f_state.emote;
    look = f_state.look;
    pairing_with = f_state.pairing_with;
    last_message = f_state.last_message;
}

static PermissionQuery permissionQuery(const ClientIdentity &f_identity, const ClientIdentity::Parts &f_parts, const QString &f_permission, int f_area_id)
{
    const ClientPerson &l_person = f_identity.person();
    return {.permission = f_permission,
            .client_identity_id = f_identity.id(),
            .area_id = f_area_id,
            .floor_id = f_parts.world->floorIdForArea(f_area_id),
            .is_authenticated = l_person.isAuthenticated(),
            // With a login system from a plugin the role counts, so only the
            // one password of the server opens everything.
            .auth_type = f_parts.authenticators->activeId() == QStringLiteral("password") ? QStringLiteral("simple") : QStringLiteral("advanced"),
            .acl_role_id = l_person.aclRoleId(),
            .ipid = l_person.ipid,
            .is_joined = l_person.isJoined(),
            .sanctions = l_person.sanctions()};
}

bool ClientIdentity::canPerform(const QString &f_permission) const { return canPerformIn(f_permission, m_area_id); }

bool ClientIdentity::canPerformIn(const QString &f_permission, int f_area_id) const
{
    return m_parts.permissions->resolve(permissionQuery(*this, m_parts, f_permission, f_area_id));
}

Resolution ClientIdentity::explainPermission(const QString &f_permission) const
{
    return m_parts.permissions->resolveExplained(permissionQuery(*this, m_parts, f_permission, m_area_id));
}

bool ClientIdentity::canActInArea() const
{
    const Area *l_area = area();
    return l_area->lockState() != Area::LockState::Spectatable || l_area->invited().contains(m_id) || canPerform(permission::area_enter);
}

bool ClientIdentity::canTakePart() const { return !spectator && canActInArea(); }

bool ClientIdentity::canModifyEvidence() const
{
    switch (area()->evidenceAccess()) {
    case EvidenceStore::Access::FreeForAll:
        return true;
    case EvidenceStore::Access::Cm:
    case EvidenceStore::Access::HiddenCm:
        return canPerform(permission::area_cm);
    case EvidenceStore::Access::Mod:
        return canPerform(permission::modify_evidence);
    }
    return false;
}

bool ClientIdentity::isSplashReady() const { return QDateTime::currentSecsSinceEpoch() - m_last_splash_time > 5; }
void ClientIdentity::startSplashCooldown() { m_last_splash_time = QDateTime::currentSecsSinceEpoch(); }

} // namespace akashi
