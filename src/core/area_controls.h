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

// Who runs an area, who gets in, and what it says about itself. Each of these
// is a command with a permission of its own, so nothing is asked here.
class AKASHI_CORE_EXPORT AreaControls
{
  public:
    AreaControls(Actions &f_actions, const PlayerDirectory &f_players, const ServerSettings &f_settings);

    // Closing an area invites everyone who is inside.
    Outcome changeLock(const Actor &f_actor, int f_area_id, LockChange f_lock);
    // Makes somebody a CM, or takes that away.
    Outcome changeOwner(const Actor &f_actor, int f_area_id, OwnerChange f_owner);
    Outcome changeStatus(const Actor &f_actor, int f_area_id, StatusChange f_status);
    Outcome changeDocument(const Actor &f_actor, int f_area_id, DocumentChange f_document);

  private:
    Actions &m_actions;
    const PlayerDirectory &m_players;
    const ServerSettings &m_settings;
};

} // namespace akashi
