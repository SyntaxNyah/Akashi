#include "core/actions/area_actions.h"

#include "akashi/area_rule.h"
#include "core/actions/evidence_actions.h"
#include "core/actions/ooc_chat_actions.h"
#include "core/client_identity.h"
#include "core/player_directory.h"
#include "world/area.h"
#include "world/jukebox.h"

namespace akashi {

// These are functions because the names of the events are not there yet when
// the variables of a file are set up.
static const ActionKind &changeLockKind()
{
    static const ActionKind s_kind{.name = QStringLiteral("change_lock"), .rule = AreaEvents::LockChanged};
    return s_kind;
}
static const ActionKind &changeOwnerKind()
{
    static const ActionKind s_kind{.name = QStringLiteral("change_owner"), .rule = AreaEvents::OwnerChanged};
    return s_kind;
}
static const ActionKind &changeStatusKind()
{
    static const ActionKind s_kind{.name = QStringLiteral("change_status"), .rule = AreaEvents::StatusChanged};
    return s_kind;
}
static const ActionKind &changeDocumentKind()
{
    static const ActionKind s_kind{.name = QStringLiteral("change_document"), .rule = AreaEvents::DocChanged};
    return s_kind;
}
static const ActionKind CHANGE_INVITATION{.name = QStringLiteral("change_invitation")};
static const ActionKind CHANGE_AREA_SETTING{.name = QStringLiteral("change_area_setting")};
static const ActionKind CHANGE_AREA_MESSAGE{.name = QStringLiteral("change_area_message")};

AreaActions::AreaActions(Actions &f_actions, const PlayerDirectory &f_players, const ServerSettings &f_settings) :
    m_actions(f_actions),
    m_players(f_players),
    m_settings(f_settings)
{
    m_actions.add<LockChange>(changeLockKind(), std::bind_front(&AreaActions::changeLock, this));
    m_actions.add<OwnerChange>(changeOwnerKind(), std::bind_front(&AreaActions::changeOwner, this));
    m_actions.add<StatusChange>(changeStatusKind(), std::bind_front(&AreaActions::changeStatus, this));
    m_actions.add<DocumentChange>(changeDocumentKind(), std::bind_front(&AreaActions::changeDocument, this));
    m_actions.add<InvitationChange>(CHANGE_INVITATION, std::bind_front(&AreaActions::changeInvitation, this));
    m_actions.add<AreaSettingChange>(CHANGE_AREA_SETTING, std::bind_front(&AreaActions::changeSetting, this));
    m_actions.add<AreaMessageChange>(CHANGE_AREA_MESSAGE, std::bind_front(&AreaActions::changeMessage, this));
}

static QString lockNotice(Area::LockState f_state)
{
    switch (f_state) {
    case Area::LockState::Locked:
        return "This area is now locked.";
    case Area::LockState::Spectatable:
        return "This area is now spectatable.";
    case Area::LockState::Free:
        break;
    }
    return "This area is now unlocked.";
}

static QString sameLockNotice(Area::LockState f_state)
{
    switch (f_state) {
    case Area::LockState::Locked:
        return "This area is already locked.";
    case Area::LockState::Spectatable:
        return "This area is already in spectate mode.";
    case Area::LockState::Free:
        break;
    }
    return "This area is not locked.";
}

Outcome AreaActions::changeLock(const Actor &f_actor, int f_area_id, LockChange f_lock)
{
    const auto l_change = [&](Action &f_action) -> Refusal {
        Area &l_area = f_action.area();
        if (l_area.lockState() == f_lock.state) {
            return sameLockNotice(f_lock.state);
        }
        l_area.setLockState(f_lock.state);
        if (f_lock.state != Area::LockState::Free) {
            const QVector<int> l_inside = l_area.identities();
            for (const int l_identity_id : l_inside) {
                l_area.invite(l_identity_id);
            }
        }
        return std::nullopt;
    };
    const auto l_packets = [&](const LockChange &f_seen, const ClientIdentity &) -> QList<Packet> { return {serverMessage(m_settings, lockNotice(f_seen.state))}; };
    return m_actions.run(changeLockKind(), f_actor, f_area_id, f_lock, noPermissionNeeded, l_change, l_packets);
}

Outcome AreaActions::changeOwner(const Actor &f_actor, int f_area_id, OwnerChange f_owner)
{
    const Area *l_owned = nullptr;
    const auto l_change = [&](Action &f_action) -> Refusal {
        Area &l_area = f_action.area();
        l_owned = &l_area;
        if (!m_players.identityById(f_owner.owner)) {
            return "Unable to find client with ID " + QString::number(f_owner.owner) + ".";
        }
        if (l_area.owners().contains(f_owner.owner) == f_owner.added) {
            return f_owner.added ? "User is already a CM in this area." : "That user is not CMed.";
        }
        if (f_owner.added) {
            l_area.addOwner(f_owner.owner);
        }
        else {
            l_area.removeOwner(f_owner.owner);
        }
        return std::nullopt;
    };
    const auto l_packets = [&](const OwnerChange &f_seen, const ClientIdentity &f_receiver) -> QList<Packet> {
        QList<Packet> l_list;
        if (f_seen.added) {
            const ClientIdentity *l_owner = m_players.identityById(f_seen.owner);
            l_list.append(serverMessage(m_settings, (l_owner ? l_owner->oocName() : QString()) + " is now CM in this area."));
        }
        // A CM also sees what is hidden. Numbers in an old list would mean
        // other evidence.
        if (f_receiver.id() == f_owner.owner && l_owned->evidenceAccess() == EvidenceStore::Access::HiddenCm) {
            l_list.append(evidenceList(*l_owned, f_receiver));
        }
        return l_list;
    };
    return m_actions.run(changeOwnerKind(), f_actor, f_area_id, f_owner, noPermissionNeeded, l_change, l_packets);
}

Outcome AreaActions::changeStatus(const Actor &f_actor, int f_area_id, StatusChange f_status)
{
    f_status.status = f_status.status.toLower();
    const auto l_change = [&](Action &f_action) -> Refusal {
        if (!f_action.area().changeStatus(f_status.status)) {
            return "That does not look like a valid status. Valid statuses are idle, rp, casing, lfp, looking-for-players, recess, gaming";
        }
        return std::nullopt;
    };
    const auto l_packets = [&](const StatusChange &f_seen, const ClientIdentity &) -> QList<Packet> {
        return {serverMessage(m_settings, f_actor.characterOrName() + " changed status to " + f_seen.status.toUpper())};
    };
    return m_actions.run(changeStatusKind(), f_actor, f_area_id, f_status, noPermissionNeeded, l_change, l_packets);
}

// AO2 has no packet for the document. Players look at it with /doc.
Outcome AreaActions::changeDocument(const Actor &f_actor, int f_area_id, DocumentChange f_document)
{
    const auto l_change = [&](Action &f_action) -> Refusal {
        f_action.area().changeDoc(f_document.document.isEmpty() ? QStringLiteral("No document.") : f_document.document);
        return std::nullopt;
    };
    const auto l_packets = [&](const DocumentChange &f_seen, const ClientIdentity &) -> QList<Packet> {
        const QString l_by = f_actor.isPlayer() ? f_actor.ooc_name : f_actor.showname;
        return {serverMessage(m_settings, l_by + (f_seen.document.isEmpty() ? " cleared the document." : " changed the document."))};
    };
    return m_actions.run(changeDocumentKind(), f_actor, f_area_id, f_document, noPermissionNeeded, l_change, l_packets);
}

Outcome AreaActions::changeInvitation(const Actor &f_actor, int f_area_id, InvitationChange f_invitation)
{
    QString l_area_name;
    const auto l_change = [&](Action &f_action) -> Refusal {
        Area &l_area = f_action.area();
        l_area_name = l_area.name();
        if (!m_players.identityById(f_invitation.player)) {
            return "No client with ID " + QString::number(f_invitation.player) + " found.";
        }
        if (f_invitation.invited) {
            return l_area.invite(f_invitation.player) ? std::nullopt : Refusal("That ID is already on the invite list.");
        }
        return l_area.uninvite(f_invitation.player) ? std::nullopt : Refusal("That ID is not on the invite list.");
    };
    const auto l_packets = [&](const InvitationChange &, const ClientIdentity &) -> QList<Packet> {
        return {serverMessage(m_settings, (f_invitation.invited ? "You were invited and given access to " : "You were uninvited from ") + l_area_name)};
    };
    const auto l_receives = [&](const ClientIdentity &f_identity) { return f_identity.id() == f_invitation.player; };
    return m_actions.run(CHANGE_INVITATION, f_actor, f_area_id, f_invitation, noPermissionNeeded, l_change, l_packets, l_receives);
}

// Empty when the area is not told.
static QString settingNotice(const AreaSettingChange &f_setting, const Actor &f_actor)
{
    if (f_setting.setting == "background_locked") {
        return f_actor.characterOrName() + (f_setting.on ? " locked the background." : " unlocked the background.");
    }
    if (f_setting.setting == "jukebox_enabled") {
        return QStringLiteral("The jukebox in this area has been ") + (f_setting.on ? "enabled." : "disabled.");
    }
    if (f_setting.setting == "medieval_mode") {
        return QStringLiteral("Hear ye, hear ye! Medieval Mode is now ") + (f_setting.on ? "enabled." : "disabled.");
    }
    if (f_setting.setting == "blankposting_allowed") {
        return (f_actor.isPlayer() ? f_actor.ooc_name : f_actor.showname) + " has set blankposting in the area to " + (f_setting.on ? "allowed." : "forbidden.");
    }
    return {};
}

Outcome AreaActions::changeSetting(const Actor &f_actor, int f_area_id, AreaSettingChange f_setting)
{
    const auto l_change = [&](Action &f_action) -> Refusal {
        Area &l_area = f_action.area();
        const auto l_switch = areaSwitches().value(f_setting.setting);
        if (!l_switch) {
            return "There is no area setting called " + f_setting.setting + ".";
        }
        if (l_area.settings().*l_switch == f_setting.on) {
            return "This area is already set that way.";
        }
        l_area.setSwitch(l_switch, f_setting.on);
        if (l_switch == &AreaSettings::jukebox_enabled) {
            // A song that has started cannot be taken back.
            f_action.afterwards([l_jukebox = l_area.jukebox(), l_is_on = f_setting.on] { l_is_on ? l_jukebox->start() : l_jukebox->stop(); });
        }
        return std::nullopt;
    };
    const auto l_packets = [&](const AreaSettingChange &f_seen, const ClientIdentity &) -> QList<Packet> {
        const QString l_notice = settingNotice(f_seen, f_actor);
        return l_notice.isEmpty() ? QList<Packet>() : QList<Packet>{serverMessage(m_settings, l_notice)};
    };
    return m_actions.run(CHANGE_AREA_SETTING, f_actor, f_area_id, f_setting, noPermissionNeeded, l_change, l_packets);
}

Outcome AreaActions::changeMessage(const Actor &f_actor, int f_area_id, AreaMessageChange f_message)
{
    const auto l_change = [&](Action &f_action) -> Refusal {
        f_action.area().changeAreaMessage(f_message.message);
        f_action.answer(f_message.message.isEmpty() ? "Cleared this area's message." : "Updated this area's message.");
        return std::nullopt;
    };
    return m_actions.run(CHANGE_AREA_MESSAGE, f_actor, f_area_id, f_message, noPermissionNeeded, l_change, nobodyIsTold);
}

} // namespace akashi
