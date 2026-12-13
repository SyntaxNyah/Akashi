#include "core/broadcaster.h"

#include "core/character_list.h"
#include "core/client_identity.h"
#include "core/client_session.h"
#include "core/player_directory.h"
#include "protocol/ao2/players.h"
#include "world/world.h"

namespace akashi {

Broadcaster::Broadcaster(World &f_world, PlayerDirectory &f_players, CharacterList &f_characters) :
    m_world(f_world),
    m_players(f_players),
    m_characters(f_characters)
{}

void Broadcaster::toAll(const Packet &f_packet) const
{
    const QVector<ClientSession *> l_clients = m_players.sessions();
    for (ClientSession *l_client : l_clients) {
        l_client->sendPacket(f_packet);
    }
}

void Broadcaster::toArea(const Packet &f_packet, int f_area_id) const
{
    const Area *l_area = m_world.areaById(f_area_id);
    if (!l_area) {
        return;
    }
    const QVector<int> l_ids = l_area->identities();
    for (const int l_id : l_ids) {
        if (ClientIdentity *l_identity = m_players.identityById(l_id)) {
            l_identity->sendPacket(f_packet);
        }
    }
}

void Broadcaster::takenCharacters(const Area &f_area) const
{
    QList<bool> l_taken(m_characters.count(), false);
    const QList<int> l_taken_ids = f_area.charactersTaken();
    for (const int l_id : l_taken_ids) {
        if (l_id >= 0 && l_id < l_taken.size()) {
            l_taken[l_id] = true;
        }
    }
    const Packet l_packet = ao2::CharactersTakenToClient{.taken = l_taken}.write();

    const QList<ClientIdentity *> l_identities = m_players.identities();
    for (ClientIdentity *l_identity : l_identities) {
        if (l_identity->areaId() != f_area.id()) {
            continue;
        }
        const ClientSession *l_client = l_identity->session();
        if (!l_client->isCharCursed()) {
            l_identity->sendPacket(l_packet);
            continue;
        }
        // Everything they may not play looks taken.
        QList<bool> l_cursed = l_taken;
        for (int i = 0; i < l_cursed.size(); ++i) {
            l_cursed[i] = l_taken[i] || !l_client->charCurseList().contains(i);
        }
        l_identity->sendPacket(ao2::CharactersTakenToClient{.taken = l_cursed}.write());
    }
}

} // namespace akashi
