#include "core/player_state_observer.h"

#include "core/client_session.h"
#include "core/player_state.h"
#include "protocol/ao2/players.h"

#include <QSet>

PlayerStateObserver::PlayerStateObserver(QObject *parent) :
    QObject{parent}
{}

PlayerStateObserver::~PlayerStateObserver() {}

void PlayerStateObserver::registerPlayer(akashi::PlayerState *f_player)
{
    Q_ASSERT(!m_players.contains(f_player));

    sendToSessions(ao2::PlayerListToClient{.player_id = f_player->id(), .update = ao2::PLAYER_LIST_ADD}.write());

    m_players.append(f_player);

    connect(f_player, &akashi::PlayerState::nameChanged, this, &PlayerStateObserver::notifyNameChanged);
    connect(f_player, &akashi::PlayerState::characterChanged, this, &PlayerStateObserver::notifyCharacterChanged);
    connect(f_player, &akashi::PlayerState::shownameChanged, this, &PlayerStateObserver::notifyShownameChanged);
    connect(f_player, &akashi::PlayerState::areaIdChanged, this, &PlayerStateObserver::notifyAreaIdChanged);

    // Catch the newcomer up on the whole roster, their own entry included.
    for (akashi::PlayerState *i_player : std::as_const(m_players)) {
        const int l_id = i_player->id();
        f_player->session()->write(ao2::PlayerListToClient{.player_id = l_id, .update = ao2::PLAYER_LIST_ADD}.write());
        f_player->session()->write(ao2::PlayerDataToClient{.player_id = l_id, .type = ao2::PLAYER_DATA_NAME, .value = i_player->oocName()}.write());
        f_player->session()->write(ao2::PlayerDataToClient{.player_id = l_id, .type = ao2::PLAYER_DATA_CHARACTER, .value = i_player->character()}.write());
        f_player->session()->write(ao2::PlayerDataToClient{.player_id = l_id, .type = ao2::PLAYER_DATA_CHARACTER_NAME, .value = i_player->showname()}.write());
        f_player->session()->write(ao2::PlayerDataToClient{.player_id = l_id, .type = ao2::PLAYER_DATA_AREA_ID, .value = QString::number(i_player->areaId())}.write());
    }
}

void PlayerStateObserver::unregisterPlayer(akashi::PlayerState *f_player)
{
    // Players that never joined are not registered, so there is nothing to do.
    if (!m_players.contains(f_player)) {
        return;
    }

    disconnect(f_player, nullptr, this, nullptr);

    m_players.removeAll(f_player);

    sendToSessions(ao2::PlayerListToClient{.player_id = f_player->id(), .update = ao2::PLAYER_LIST_REMOVE}.write());
}

void PlayerStateObserver::clear()
{
    for (akashi::PlayerState *i_player : std::as_const(m_players)) {
        disconnect(i_player, nullptr, this, nullptr);
    }
    m_players.clear();
}

void PlayerStateObserver::sendToSessions(const akashi::Packet &f_packet)
{
    QSet<akashi::ClientSession *> l_sent;
    for (akashi::PlayerState *i_player : std::as_const(m_players)) {
        akashi::ClientSession *l_session = i_player->session();
        if (!l_sent.contains(l_session)) {
            l_sent.insert(l_session);
            l_session->write(f_packet);
        }
    }
}

void PlayerStateObserver::notifyNameChanged(const QString &f_name)
{
    sendToSessions(ao2::PlayerDataToClient{.player_id = qobject_cast<akashi::PlayerState *>(sender())->id(), .type = ao2::PLAYER_DATA_NAME, .value = f_name}.write());
}

void PlayerStateObserver::notifyCharacterChanged(const QString &f_character)
{
    sendToSessions(ao2::PlayerDataToClient{.player_id = qobject_cast<akashi::PlayerState *>(sender())->id(), .type = ao2::PLAYER_DATA_CHARACTER, .value = f_character}.write());
}

void PlayerStateObserver::notifyShownameChanged(const QString &f_showname)
{
    sendToSessions(ao2::PlayerDataToClient{.player_id = qobject_cast<akashi::PlayerState *>(sender())->id(), .type = ao2::PLAYER_DATA_CHARACTER_NAME, .value = f_showname}.write());
}

void PlayerStateObserver::notifyAreaIdChanged(int f_area_id)
{
    sendToSessions(ao2::PlayerDataToClient{.player_id = qobject_cast<akashi::PlayerState *>(sender())->id(), .type = ao2::PLAYER_DATA_AREA_ID, .value = QString::number(f_area_id)}.write());
}
