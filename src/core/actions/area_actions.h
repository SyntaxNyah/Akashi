#pragma once

#include "akashi_core_export.h"
#include "core/actions.h"

#include <QObject>
#include <QString>

class ServerSettings;

namespace akashi {

class PlayerDirectory;

struct AKASHI_CORE_EXPORT LockChange
{
    Q_GADGET
    Q_PROPERTY(akashi::Area::LockState state MEMBER state)

  public:
    Area::LockState state = Area::LockState::Free;
};

struct AKASHI_CORE_EXPORT OwnerChange
{
    Q_GADGET
    Q_PROPERTY(int owner MEMBER owner)
    Q_PROPERTY(bool added MEMBER added)

  public:
    int owner = -1; // the player id
    bool added = true;
};

struct AKASHI_CORE_EXPORT StatusChange
{
    Q_GADGET
    Q_PROPERTY(QString status MEMBER status)

  public:
    QString status;
};

struct AKASHI_CORE_EXPORT DocumentChange
{
    Q_GADGET
    Q_PROPERTY(QString document MEMBER document)

  public:
    QString document; // empty clears it
};

struct AKASHI_CORE_EXPORT InvitationChange
{
    Q_GADGET
    Q_PROPERTY(int player MEMBER player)
    Q_PROPERTY(bool invited MEMBER invited)

  public:
    int player = -1;
    bool invited = true;
};

struct AKASHI_CORE_EXPORT AreaSettingChange
{
    Q_GADGET
    Q_PROPERTY(QString setting MEMBER setting)
    Q_PROPERTY(bool on MEMBER on)

  public:
    QString setting; // one of areaSwitches()
    bool on = false;
};

struct AKASHI_CORE_EXPORT AreaMessageChange
{
    Q_GADGET
    Q_PROPERTY(QString message MEMBER message)

  public:
    QString message; // empty clears it
};

// Who runs an area, who gets in, and what it says about itself. Each of these
// is a command with a permission of its own, so nothing is asked here.
class AKASHI_CORE_EXPORT AreaActions
{
  public:
    AreaActions(Actions &f_actions, const PlayerDirectory &f_players, const ServerSettings &f_settings);

    // Closing an area invites everyone who is inside.
    Outcome changeLock(const Actor &f_actor, int f_area_id, LockChange f_lock);
    // Makes somebody a CM, or takes that away.
    Outcome changeOwner(const Actor &f_actor, int f_area_id, OwnerChange f_owner);
    Outcome changeStatus(const Actor &f_actor, int f_area_id, StatusChange f_status);
    Outcome changeDocument(const Actor &f_actor, int f_area_id, DocumentChange f_document);
    // Only the player is told.
    Outcome changeInvitation(const Actor &f_actor, int f_area_id, InvitationChange f_invitation);
    // The area is told of some of them, the others are only seen by whoever
    // runs into them.
    Outcome changeSetting(const Actor &f_actor, int f_area_id, AreaSettingChange f_setting);
    // What players read when they come in.
    Outcome changeMessage(const Actor &f_actor, int f_area_id, AreaMessageChange f_message);

  private:
    Actions &m_actions;
    const PlayerDirectory &m_players;
    const ServerSettings &m_settings;
};

} // namespace akashi
