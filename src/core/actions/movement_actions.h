#pragma once

#include "akashi_core_export.h"
#include "core/actions.h"

#include <QObject>

class ServerSettings;

namespace akashi {

class AreaRules;
class Broadcaster;
class CharacterList;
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

// Goes from one area to another. The rules of the new area are asked.
class AKASHI_CORE_EXPORT MovementActions
{
  public:
    MovementActions(Actions &f_actions, const PlayerDirectory &f_players, const World &f_world, const CharacterList &f_characters,
                    const AreaRules &f_rules, const Broadcaster &f_broadcaster, const ServerSettings &f_settings);

    // Who moves is the actor, also when somebody else sends them away.
    Outcome changeArea(const Actor &f_actor, AreaMove f_move);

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
    const AreaRules &m_rules;
    const Broadcaster &m_broadcaster;
    const ServerSettings &m_settings;
};

} // namespace akashi
