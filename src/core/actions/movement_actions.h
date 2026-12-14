#pragma once

#include "akashi_core_export.h"
#include "core/actions.h"

#include <QObject>

class ServerSettings;

namespace akashi {

class AreaOverview;
class Broadcaster;
class CharacterList;
class Events;
class PlayerDirectory;
class World;

struct AKASHI_CORE_EXPORT AreaMove
{
    Q_GADGET
    Q_PROPERTY(int area MEMBER area)
    Q_PROPERTY(int from_area MEMBER from_area)
    Q_PROPERTY(int from_floor MEMBER from_floor)
    Q_PROPERTY(bool character_taken MEMBER character_taken)

  public:
    int area = -1;
    // The server fills in the rest.
    int from_area = -1;
    int from_floor = -1;
    // Somebody else has the character there, so the player lost it.
    bool character_taken = false;
};

// Who is where: joining, going from one area to another, and leaving.
class AKASHI_CORE_EXPORT MovementActions
{
  public:
    MovementActions(Actions &f_actions, const PlayerDirectory &f_players, const World &f_world, const CharacterList &f_characters,
                    const Events &f_events, const AreaOverview &f_overview, const Broadcaster &f_broadcaster, const ServerSettings &f_settings);

    // The rules of the new area are asked.
    // Who moves is the actor, also when somebody else sends them away.
    Outcome changeArea(const Actor &f_actor, AreaMove f_move);

    // Lets a connection join the server. The rules of the area where everybody
    // starts are asked. f_welcome is called once nobody refused it, and before
    // anybody hears of it. They are in no area yet.
    Outcome joinServer(ClientIdentity &f_identity, const std::function<void()> &f_welcome);
    // Puts a new player into the area that they start in.
    void enter(ClientIdentity &f_identity) const;
    // For somebody whose area is gone. They are shown the new one.
    void moveFromRemovedArea(ClientIdentity &f_identity, int f_area_id) const;

    // Gives up the area, the character, invitations and being CM. This is no
    // action, because nobody can refuse it.
    void leave(ClientIdentity &f_identity) const;
    // Only invitations and being CM.
    void giveUpAreas(const ClientIdentity &f_identity) const;
    // For somebody who comes back after their connection was lost: the same
    // area, invitations and areas that they are CM of. The old identity has to
    // be there still, because an area without a CM is unlocked.
    void takeOver(const ClientIdentity &f_lost, ClientIdentity &f_returning) const;

  private:
    Actions &m_actions;
    const PlayerDirectory &m_players;
    const World &m_world;
    const CharacterList &m_characters;
    const Events &m_events;
    const AreaOverview &m_overview;
    const Broadcaster &m_broadcaster;
    const ServerSettings &m_settings;
};

} // namespace akashi
