#include "core/actions/character_actions.h"

#include "akashi/area_rule.h"
#include "akashi/sanctions.h"
#include "core/actions/evidence_actions.h"
#include "core/broadcaster.h"
#include "core/client_identity.h"
#include "core/client_person.h"
#include "core/player_directory.h"
#include "packets/text_utils.h"
#include "protocol/ao2/chat.h"
#include "protocol/ao2/handshake.h"
#include "protocol/ao2/players.h"
#include "world/area.h"

namespace akashi {

// A function because the names of the events are not there yet when the
// variables of a file are set up.
static const ActionKind &changeCharacterKind()
{
    static const ActionKind s_kind{.name = QStringLiteral("change_character"), .rule = AreaEvents::CharacterChanged};
    return s_kind;
}

CharacterActions::CharacterActions(Actions &f_actions, const PlayerDirectory &f_players, const CharacterList &f_characters, const Broadcaster &f_broadcaster) :
    m_actions(f_actions),
    m_players(f_players),
    m_characters(f_characters),
    m_broadcaster(f_broadcaster)
{
    m_actions.add<CharacterChange>(changeCharacterKind(), std::bind_front(&CharacterActions::change, this));
}

Outcome CharacterActions::change(const Actor &f_actor, int f_area_id, CharacterChange f_change)
{
    ClientIdentity *l_who = m_players.identityById(f_actor.client_identity_id);
    if (!l_who) {
        return {false, "Only a player can change the character."};
    }
    f_change.list = &m_characters;
    f_change.from_character_id = m_characters.idOf(l_who->character());
    const bool l_gives_back = f_change.character_id < 0;
    ActionKind l_kind = changeCharacterKind();
    if (l_gives_back) {
        // This claims nothing, so there is nothing for the rules to say.
        l_kind.rule.clear();
    }

    const auto l_permission = [&](const ClientIdentity &f_identity) -> Refusal {
        // Somebody with a curse may still look at the character list.
        const bool l_is_allowed = f_identity.person().mayPlay(f_change.character_id) || (f_change.character_id < 0 && f_change.shows_selection);
        return l_is_allowed && f_change.character_id < m_characters.count() ? std::nullopt : Refusal(QString());
    };
    bool l_is_changed = false;
    bool l_is_evidence_new = false;
    const auto l_change = [&](Action &f_action) -> Refusal {
        Area &l_area = f_action.area();
        if (l_who->area() != &l_area) {
            return "The player is in another area.";
        }
        if (l_gives_back && f_change.character_id >= 0) {
            return "Giving a character back cannot be turned into taking one.";
        }
        // A plugin or a rule may have picked another one.
        if (const Refusal l_refusal = l_permission(*l_who)) {
            return l_refusal;
        }
        f_change.from_character_id = m_characters.idOf(l_who->character());
        if (f_change.character_id < 0 && l_who->person().hasSanction(sanction::charcurse)) {
            // Without a character they would be free of the curse, so they
            // keep it and only see the list.
            f_change.character_id = f_change.from_character_id;
            return std::nullopt;
        }
        // For -1 the area always answers false.
        if (!l_area.changeCharacter(f_change.from_character_id, f_change.character_id) && f_change.character_id >= 0) {
            return QString();
        }
        l_is_changed = true;
        if (f_change.character_id >= 0) {
            // Other positions show other evidence.
            l_is_evidence_new = !l_who->pos.isEmpty();
            l_who->pos.clear();
        }
        l_who->setCharacter(f_change.character());
        l_who->char_id = std::max(f_change.character_id, -1);
        l_who->spectator = f_change.character_id < 0;
        l_who->pairing_with = -1;
        return std::nullopt;
    };
    const auto l_packets = [&](const CharacterChange &, const ClientIdentity &f_receiver) {
        const bool l_is_theirs = &f_receiver == l_who;
        QList<Packet> l_list;
        if (l_is_theirs && l_is_evidence_new) {
            l_list.append(evidenceList(*l_who->area(), *l_who));
        }
        if (l_is_changed && f_change.from_character_id != f_change.character_id) {
            l_list.append(m_broadcaster.takenCharactersFor(*l_who->area(), f_receiver));
        }
        if (l_is_theirs && l_is_changed && f_change.character_id >= 0) {
            l_list.append(ao2::CharacterToClient{.player_id = l_who->id(), .character = f_change.character_id}.write());
        }
        if (l_is_theirs && f_change.shows_selection) {
            l_list.append(ao2::JoinToClient{}.write());
        }
        return l_list;
    };
    return m_actions.run(l_kind, f_actor, f_area_id, f_change, l_permission, l_change, l_packets);
}

void CharacterActions::changePosition(ClientIdentity &f_identity, const QString &f_position) const
{
    const QString l_position = sanitizePosition(f_position);
    if (f_identity.pos != l_position) {
        f_identity.pos = l_position;
        // Other positions show other evidence.
        f_identity.sendPacket(evidenceList(*f_identity.area(), f_identity));
    }
    // It can be another one than was asked for.
    f_identity.sendServerMessage("Position changed to " + l_position + ".");
    f_identity.sendPacket(ao2::PositionToClient{.position = l_position}.write());
}

} // namespace akashi
