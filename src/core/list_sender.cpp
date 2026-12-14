#include "core/list_sender.h"

#include "core/client_identity.h"
#include "core/client_person.h"
#include "world/area.h"

#include <functional>
#include <utility>

namespace akashi {

ListSender::ListSender(QObject *parent) :
    QObject(parent)
{
    m_timer.setSingleShot(true);
    m_timer.setInterval(0);
    connect(&m_timer, &QTimer::timeout, this, &ListSender::sendChanges);
}

void ListSender::sendTo(ClientIdentity &f_identity, const QString &f_list, const ListMaker &f_maker)
{
    if (!m_sent.contains(&f_identity)) {
        connect(&f_identity, &ClientIdentity::areaIdChanged, this, std::bind_front(&ListSender::checkPlayer, this, &f_identity));
        connect(&f_identity, &QObject::destroyed, this, &ListSender::forget);
    }
    const Packet l_packet = f_maker(f_identity);
    m_sent[&f_identity].insert(f_list, {f_maker, l_packet});
    f_identity.sendPacket(l_packet);
}

void ListSender::forget(QObject *f_identity)
{
    // Only the address is used, the rest of it is gone already.
    auto *l_identity = static_cast<ClientIdentity *>(f_identity);
    m_sent.remove(l_identity);
    m_to_check.remove(l_identity);
}

void ListSender::checkPlayer(ClientIdentity *f_identity)
{
    if (m_sent.contains(f_identity)) {
        m_to_check.insert(f_identity);
        m_timer.start();
    }
}

void ListSender::checkPerson(const ClientPerson &f_person)
{
    for (ClientIdentity *l_identity : f_person.identities) {
        checkPlayer(l_identity);
    }
}

void ListSender::checkArea(int f_area_id)
{
    for (auto l_player = m_sent.keyBegin(); l_player != m_sent.keyEnd(); ++l_player) {
        if ((*l_player)->areaId() == f_area_id) {
            checkPlayer(*l_player);
        }
    }
}

void ListSender::checkEverybody()
{
    for (auto l_player = m_sent.keyBegin(); l_player != m_sent.keyEnd(); ++l_player) {
        checkPlayer(*l_player);
    }
}

void ListSender::watchArea(Area *f_area)
{
    connect(f_area, &Area::ownersChanged, this, [this, f_area] { checkArea(f_area->id()); });
}

void ListSender::sendChanges()
{
    const QSet<ClientIdentity *> l_players = std::exchange(m_to_check, {});
    for (ClientIdentity *l_player : l_players) {
        QMap<QString, Sent> &l_lists = m_sent[l_player];
        for (Sent &l_list : l_lists) {
            const Packet l_packet = l_list.maker(*l_player);
            if (l_packet.fields() != l_list.last.fields()) {
                l_list.last = l_packet;
                l_player->sendPacket(l_packet);
            }
        }
    }
}

} // namespace akashi
