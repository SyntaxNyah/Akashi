#pragma once

#include "akashi_core_export.h"
#include "core/actions.h"
#include "core/character_list.h"

#include <QObject>
#include <QString>

namespace akashi {

class Broadcaster;
class PlayerDirectory;

struct AKASHI_CORE_EXPORT CharacterChange
{
    Q_GADGET
    Q_PROPERTY(int character_id MEMBER character_id)
    Q_PROPERTY(QString character READ character)
    Q_PROPERTY(int from_character_id MEMBER from_character_id)
    Q_PROPERTY(bool shows_selection MEMBER shows_selection)

  public:
    int character_id = -1; // -1 gives the character back
    // Sends the client back to its character list afterwards.
    bool shows_selection = false;
    // The server fills in the rest.
    int from_character_id = -1;
    const CharacterList *list = nullptr;

    // Its name, which always fits the number.
    QString character() const { return list ? list->nameOf(character_id) : QString(); }
};

// Takes a character of the server's list, or gives it back.
class AKASHI_CORE_EXPORT CharacterActions
{
  public:
    CharacterActions(Actions &f_actions, const PlayerDirectory &f_players, const CharacterList &f_characters, const Broadcaster &f_broadcaster);

    // The text of the outcome is empty when somebody else has the character or
    // the player may not have it.
    Outcome change(const Actor &f_actor, int f_area_id, CharacterChange f_change);

    // Where they stand in the courtroom. This is no action, because nobody can
    // refuse it.
    void changePosition(ClientIdentity &f_identity, const QString &f_position) const;

  private:
    Actions &m_actions;
    const PlayerDirectory &m_players;
    const CharacterList &m_characters;
    const Broadcaster &m_broadcaster;
};

} // namespace akashi
