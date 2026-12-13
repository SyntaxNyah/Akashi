#include "core/player_list.h"

#include "core/client_identity.h"
#include "core/client_session.h"
#include "protocol/ao2/players.h"

#include <QSet>

PlayerList::PlayerList(QObject *parent) :
    QObject{parent}
{}

PlayerList::~PlayerList() {}

void PlayerList::addIdentity(akashi::ClientIdentity *f_identity)
{
    Q_ASSERT(!m_identities.contains(f_identity));

    sendToSessions(ao2::PlayerListToClient{.player_id = f_identity->id(), .update = ao2::PLAYER_LIST_ADD}.write());

    m_identities.append(f_identity);

    connect(f_identity, &akashi::ClientIdentity::nameChanged, this, &PlayerList::notifyNameChanged);
    connect(f_identity, &akashi::ClientIdentity::characterChanged, this, &PlayerList::notifyCharacterChanged);
    connect(f_identity, &akashi::ClientIdentity::shownameChanged, this, &PlayerList::notifyShownameChanged);
    connect(f_identity, &akashi::ClientIdentity::areaIdChanged, this, &PlayerList::notifyAreaIdChanged);

    // Catch the newcomer up on the whole roster, their own entry included.
    for (akashi::ClientIdentity *l_identity : std::as_const(m_identities)) {
        const int l_id = l_identity->id();
        f_identity->session()->write(ao2::PlayerListToClient{.player_id = l_id, .update = ao2::PLAYER_LIST_ADD}.write());
        f_identity->session()->write(ao2::PlayerDataToClient{.player_id = l_id, .type = ao2::PLAYER_DATA_NAME, .value = l_identity->oocName()}.write());
        f_identity->session()->write(ao2::PlayerDataToClient{.player_id = l_id, .type = ao2::PLAYER_DATA_CHARACTER, .value = l_identity->character()}.write());
        f_identity->session()->write(ao2::PlayerDataToClient{.player_id = l_id, .type = ao2::PLAYER_DATA_CHARACTER_NAME, .value = l_identity->showname()}.write());
        f_identity->session()->write(ao2::PlayerDataToClient{.player_id = l_id, .type = ao2::PLAYER_DATA_AREA_ID, .value = QString::number(l_identity->areaId())}.write());
    }
}

void PlayerList::removeIdentity(akashi::ClientIdentity *f_identity)
{
    // Players that never joined are not registered, so there is nothing to do.
    if (!m_identities.contains(f_identity)) {
        return;
    }

    disconnect(f_identity, nullptr, this, nullptr);

    m_identities.removeAll(f_identity);

    sendToSessions(ao2::PlayerListToClient{.player_id = f_identity->id(), .update = ao2::PLAYER_LIST_REMOVE}.write());
}

void PlayerList::clear()
{
    for (akashi::ClientIdentity *l_identity : std::as_const(m_identities)) {
        disconnect(l_identity, nullptr, this, nullptr);
    }
    m_identities.clear();
}

void PlayerList::sendToSessions(const akashi::Packet &f_packet)
{
    QSet<akashi::ClientSession *> l_sent;
    for (akashi::ClientIdentity *l_identity : std::as_const(m_identities)) {
        akashi::ClientSession *l_session = l_identity->session();
        if (!l_sent.contains(l_session)) {
            l_sent.insert(l_session);
            l_session->write(f_packet);
        }
    }
}

void PlayerList::notifyNameChanged(const QString &f_name)
{
    sendToSessions(ao2::PlayerDataToClient{.player_id = qobject_cast<akashi::ClientIdentity *>(sender())->id(), .type = ao2::PLAYER_DATA_NAME, .value = f_name}.write());
}

void PlayerList::notifyCharacterChanged(const QString &f_character)
{
    sendToSessions(ao2::PlayerDataToClient{.player_id = qobject_cast<akashi::ClientIdentity *>(sender())->id(), .type = ao2::PLAYER_DATA_CHARACTER, .value = f_character}.write());
}

void PlayerList::notifyShownameChanged(const QString &f_showname)
{
    sendToSessions(ao2::PlayerDataToClient{.player_id = qobject_cast<akashi::ClientIdentity *>(sender())->id(), .type = ao2::PLAYER_DATA_CHARACTER_NAME, .value = f_showname}.write());
}

void PlayerList::notifyAreaIdChanged(int f_area_id)
{
    sendToSessions(ao2::PlayerDataToClient{.player_id = qobject_cast<akashi::ClientIdentity *>(sender())->id(), .type = ao2::PLAYER_DATA_AREA_ID, .value = QString::number(f_area_id)}.write());
}
