#include "core/actions/movement_actions.h"

#include "akashi/permissions.h"
#include "core/area_overview.h"
#include "core/broadcaster.h"
#include "core/character_list.h"
#include "core/client_identity.h"
#include "core/client_person.h"
#include "core/events.h"
#include "core/player_directory.h"
#include "core/server_message.h"
#include "protocol/ao2/handshake.h"
#include "world/area.h"
#include "world/world.h"

namespace akashi {

static const QString CHANGE_AREA = QStringLiteral("change_area");
static const QString JOIN_SERVER = QStringLiteral("join_server");

// Joining has nothing that could be changed.
struct ServerJoin
{
    Q_GADGET
};

MovementActions::MovementActions(Actions &f_actions, const PlayerDirectory &f_players, const World &f_world, const CharacterList &f_characters,
                                 const Events &f_events, const AreaOverview &f_overview, const Broadcaster &f_broadcaster, const ServerSettings &f_settings) :
    m_actions(f_actions),
    m_players(f_players),
    m_world(f_world),
    m_characters(f_characters),
    m_events(f_events),
    m_overview(f_overview),
    m_broadcaster(f_broadcaster),
    m_settings(f_settings)
{
    m_actions.add<AreaMove>(CHANGE_AREA, [this](const Actor &f_actor, int, const AreaMove &f_move) { return changeArea(f_actor, f_move); });
    m_actions.add(JOIN_SERVER);
}

Outcome MovementActions::changeArea(const Actor &f_actor, AreaMove f_move)
{
    ClientIdentity *l_who = m_players.identityById(f_actor.client_identity_id);
    if (!l_who) {
        return {false, "Only a player can change the area."};
    }
    if (!m_world.areaById(f_move.area)) {
        return {false, "That does not look like a valid area ID."};
    }
    const int l_area_id = f_move.area;
    const QString l_area_name = m_world.areaName(l_area_id);
    const QString l_already_there = "You are already in area " + l_area_name;
    Area *l_from = l_who->area();
    int l_character = m_characters.idOf(l_who->character());
    f_move.from_area = l_from->id();
    f_move.from_floor = l_from->floorId();
    f_move.character_taken = false;

    const auto l_permission = [&](const ClientIdentity &f_identity) -> Refusal {
        if (f_identity.areaId() == l_area_id) {
            return l_already_there;
        }
        // A closed area lets in those who are invited, and staff anywhere.
        return f_identity.canPerformIn(permission::area_enter, l_area_id) ? std::nullopt : Refusal("Area " + l_area_name + " is locked.");
    };
    const auto l_change = [&](Action &f_action) -> Refusal {
        Area &l_area = f_action.area();
        // The rules of this area were asked, not those of another one.
        if (f_move.area != l_area_id) {
            return "The area somebody goes to cannot be changed on the way.";
        }
        // A plugin that was asked may have moved them already.
        l_from = l_who->area();
        if (l_from == &l_area) {
            return l_already_there;
        }
        l_character = m_characters.idOf(l_who->character());
        f_move.from_area = l_from->id();
        f_move.from_floor = l_from->floorId();
        f_move.character_taken = l_character >= 0 && l_area.charactersTaken().contains(l_character);

        l_from->leave(l_character, l_who->id());
        if (f_move.character_taken) {
            l_who->setCharacter(QString());
            l_who->char_id = -1;
        }
        l_who->pairing_with = -1;
        l_area.enter(f_move.character_taken ? -1 : l_character, l_who->id());
        l_who->setAreaId(l_area.id());
        f_action.tellAlso(*l_from);
        f_action.onceTold([this, l_id = l_who->id(), l_left = QPointer<Area>(l_from), l_entered = QPointer<Area>(&l_area), l_from_floor = f_move.from_floor] {
            ClientIdentity *l_moved = m_players.identityById(l_id);
            if (!l_moved) {
                return;
            }
            m_overview.show(*l_moved, l_from_floor);
            // Areas are numbered by their place, which may have moved by now.
            const auto l_number = [](const Area *f_area) { return f_area ? f_area->id() : -1; };
            m_events.tell(LeftAreaEvent{.to_area = l_number(l_entered)}, l_moved->actor(), l_left);
            m_events.tell(EnteredAreaEvent{.from_area = l_number(l_left)}, l_moved->actor(), l_entered);
        });
        return std::nullopt;
    };
    const auto l_packets = [&](const AreaMove &, const ClientIdentity &f_receiver) -> QList<Packet> {
        const bool l_has_moved = &f_receiver == l_who;
        const Area *l_receiver_area = f_receiver.area();
        const bool l_is_list_new = l_character >= 0 && (l_receiver_area == l_from || !f_move.character_taken);
        QList<Packet> l_list;
        if (l_has_moved || l_is_list_new) {
            l_list.append(m_broadcaster.takenCharactersFor(*l_receiver_area, f_receiver));
        }
        if (l_has_moved && f_move.character_taken) {
            l_list.append(ao2::JoinToClient{}.write());
        }
        if (l_has_moved) {
            l_list.append(serverMessage(m_settings, "You moved to area " + l_area_name));
        }
        return l_list;
    };
    return m_actions.run(CHANGE_AREA, f_actor, l_area_id, f_move, l_permission, l_change, l_packets);
}

Outcome MovementActions::joinServer(ClientIdentity &f_identity, const std::function<void()> &f_welcome)
{
    ServerJoin l_join;
    const auto l_change = [&](Action &f_action) -> Refusal {
        f_identity.person().advanceStage(ClientPerson::Stage::Joined);
        f_action.afterwards(f_welcome);
        return std::nullopt;
    };
    return m_actions.run(JOIN_SERVER, f_identity.actor(), f_identity.areaId(), l_join, noPermissionNeeded, l_change, nobodyIsTold);
}

void MovementActions::enter(ClientIdentity &f_identity) const
{
    Area &l_area = *f_identity.area();
    l_area.enter(m_characters.idOf(f_identity.character()), f_identity.id());
    m_events.tell(EnteredAreaEvent{}, f_identity.actor(), &l_area);
}

void MovementActions::moveFromRemovedArea(ClientIdentity &f_identity, int f_area_id) const
{
    m_events.tell(LeftAreaEvent{.to_area = f_area_id}, f_identity.actor());
    f_identity.setAreaId(f_area_id);
    Area &l_area = *f_identity.area();
    l_area.enter(m_characters.idOf(f_identity.character()), f_identity.id());
    m_overview.show(f_identity);
    m_events.tell(EnteredAreaEvent{}, f_identity.actor(), &l_area);
}

void MovementActions::leave(ClientIdentity &f_identity) const
{
    Area &l_left = *f_identity.area();
    l_left.leave(m_characters.idOf(f_identity.character()), f_identity.id());
    m_events.tell(LeftAreaEvent{}, f_identity.actor(), &l_left);
    if (!f_identity.character().isEmpty()) {
        m_broadcaster.takenCharacters(l_left);
    }
    giveUpAreas(f_identity);
}

void MovementActions::takeOver(const ClientIdentity &f_lost, ClientIdentity &f_returning) const
{
    f_returning.setAreaId(f_lost.areaId());
    const QVector<Area *> l_areas = m_world.areas();
    for (Area *l_area : l_areas) {
        if (l_area->invited().contains(f_lost.id())) {
            l_area->invite(f_returning.id());
        }
        if (l_area->owners().contains(f_lost.id())) {
            l_area->addOwner(f_returning.id());
        }
    }
}

void MovementActions::giveUpAreas(const ClientIdentity &f_identity) const
{
    const QVector<Area *> l_areas = m_world.areas();
    for (Area *l_area : l_areas) {
        l_area->uninvite(f_identity.id());
        l_area->removeOwner(f_identity.id());
    }
}

} // namespace akashi

#include "movement_actions.moc"
