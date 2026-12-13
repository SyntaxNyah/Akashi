#include "core/client_identity.h"

#include "akashi/area_rule.h"
#include "akashi/permissions.h"
#include "core/actions/evidence_actions.h"
#include "core/actions/ooc_chat_actions.h"
#include "core/arup_broadcaster.h"
#include "core/authenticator_registry.h"
#include "core/broadcaster.h"
#include "core/character_list.h"
#include "core/client_session.h"
#include "core/permission_registry.h"
#include "core/server_parts.h"
#include "core/text_filter_registry.h"
#include "packets/text_utils.h"
#include "protocol/ao2/chat.h"
#include "protocol/ao2/handshake.h"
#include "protocol/ao2/names.h"
#include "protocol/ao2/players.h"
#include "world/area.h"
#include "world/floor.h"
#include "world/rule_registry.h"
#include "world/world.h"

#include <QDateTime>

namespace akashi {

ClientIdentity::ClientIdentity(int f_id, ClientSession *f_session, const ServerParts &f_parts) :
    QObject(f_session),
    m_id(f_id),
    m_session(f_session),
    m_parts(f_parts)
{}

Actor ClientIdentity::actor() const
{
    return {.client_session_id = m_session->sessionId(),
            .client_identity_id = m_id,
            .character_id = m_parts.characters->idOf(m_character),
            .character = m_character,
            .showname = m_showname,
            .ooc_name = m_ooc_name,
            .ipid = m_session->ipid()};
}

void ClientIdentity::sendPacket(const Packet &f_packet)
{
    Packet l_packet = f_packet;
    if (m_session->identities.size() > 1) {
        l_packet.setPlayer(m_id);
    }
    m_session->write(l_packet);
}

void ClientIdentity::sendServerMessage(const QString &f_message) { sendPacket(serverMessage(*m_parts.settings, f_message)); }
Area *ClientIdentity::area() const { return m_parts.world->areaById(m_area_id); }

bool ClientIdentity::isAuthenticated() const { return m_session->isAuthenticated(); }
bool ClientIdentity::isGlobalEnabled() const { return m_session->isGlobalEnabled(); }
bool ClientIdentity::isAdvertEnabled() const { return m_session->isAdvertEnabled(); }
bool ClientIdentity::isPmMuted() const { return m_session->isPmMuted(); }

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
    return {area(), m_character, char_id, spectator, m_showname, iniswap, pos, offset, flipping, emote, pairing_with, last_message};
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
    emote = f_state.emote;
    pairing_with = f_state.pairing_with;
    last_message = f_state.last_message;
}

static PermissionQuery permissionQuery(const ClientIdentity &f_identity, const ServerParts &f_parts, const QString &f_permission, int f_area_id)
{
    const ClientSession &l_session = *f_identity.session();
    return {.permission = f_permission,
            .client_identity_id = f_identity.id(),
            .area_id = f_area_id,
            .floor_id = f_parts.world->floorIdForArea(f_area_id),
            .is_authenticated = l_session.isAuthenticated(),
            // With a login system from a plugin the role counts, so only the
            // one password of the server opens everything.
            .auth_type = f_parts.authenticators->activeId() == QStringLiteral("password") ? QStringLiteral("simple") : QStringLiteral("advanced"),
            .acl_role_id = l_session.aclRoleId(),
            .ipid = l_session.ipid(),
            .is_joined = l_session.isJoined(),
            .sanctions = l_session.sanctions};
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

std::optional<QString> ClientIdentity::applyTextFilters(const QString &f_text, TextChannel f_channel) const
{
    TextFilterContext l_context;
    l_context.client_session_id = m_session->sessionId();
    l_context.client_identity_id = m_id;
    l_context.ipid = m_session->ipid();
    l_context.channel = f_channel;
    return m_parts.text_filters->apply(f_text, m_session->sanctions, f_channel, l_context);
}

// What rules and observers get to see. Values of the event itself win, like the
// character that an IC message names.
static RuleContext ruleContext(const ClientIdentity &f_identity, const ServerParts &f_parts, const QVariantMap &f_values, int f_area_id)
{
    RuleContext l_context;
    l_context.client_session_id = f_identity.session()->sessionId();
    l_context.client_identity_id = f_identity.id();
    l_context.area_id = f_area_id;
    l_context.floor_id = f_parts.world->floorIdForArea(f_area_id);
    l_context.services = f_parts.services;
    l_context.payload = {{QStringLiteral("client_session_id"), l_context.client_session_id},
                         {QStringLiteral("client_identity_id"), l_context.client_identity_id},
                         {QStringLiteral("char_name"), f_identity.character()},
                         {QStringLiteral("ooc_name"), f_identity.oocName()}};
    l_context.payload.insert(f_values);
    return l_context;
}

static Refusal askRules(const ServerParts &f_parts, const QString &f_event, const RuleContext &f_context)
{
    const Area *l_area = f_parts.world->areaById(f_context.area_id);
    const Floor *l_floor = f_parts.world->floorById(f_context.floor_id);
    const RuleVerdict l_verdict = RuleRegistry::checkBefore(f_event, f_context, l_area ? l_area->beforeRules() : QVector<BeforeRuleEntry>(),
                                                            l_floor ? l_floor->before_rules : QVector<BeforeRuleEntry>());
    return l_verdict.allowed ? std::nullopt : Refusal(l_verdict.reason);
}

Refusal ClientIdentity::checkBeforeRule(const QString &f_event, const QVariantMap &f_values) const
{
    return askRules(m_parts, f_event, ruleContext(*this, m_parts, f_values, m_area_id));
}

void ClientIdentity::runAfterRule(const QString &f_event, const QVariantMap &f_values) const
{
    const RuleContext l_context = ruleContext(*this, m_parts, f_values, m_area_id);
    const Area *l_area = area();
    const Floor *l_floor = m_parts.world->floorById(l_context.floor_id);
    RuleRegistry::runAfter(f_event, l_context, l_area ? l_area->afterRules() : QVector<AfterRuleEntry>(), l_floor ? l_floor->after_rules : QVector<AfterRuleEntry>());
    m_parts.rules->notifyObservers(f_event, l_context);
}

void ClientIdentity::setPosition(const QString &f_position)
{
    const QString l_position = sanitizePosition(f_position);
    if (pos != l_position) {
        pos = l_position;
        updateEvidenceList();
    }
}

void ClientIdentity::changePosition(const QString &f_position)
{
    setPosition(f_position);
    // It can be another one than was asked for.
    sendServerMessage("Position changed to " + pos + ".");
    sendPacket(ao2::PositionToClient{.position = pos}.write());
}

void ClientIdentity::updateEvidenceList() { sendPacket(evidenceList(*area(), *this)); }

QStringList ClientIdentity::floorAreaNames() const
{
    const Floor *l_floor = m_parts.world->floorById(m_parts.world->floorIdForArea(m_area_id));
    if (!l_floor) {
        return m_parts.world->areaNames();
    }
    QStringList l_names;
    for (const int l_area_id : l_floor->area_ids) {
        l_names.append(m_parts.world->areaName(l_area_id));
    }
    return l_names;
}

void ClientIdentity::sendFullArup() const { m_parts.area_updates->sendFullArup(m_id, m_parts.world->floorIdForArea(m_area_id)); }

} // namespace akashi
