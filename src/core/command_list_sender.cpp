#include "core/command_list_sender.h"

#include "commands/command_registry.h"
#include "core/client_identity.h"
#include "core/client_person.h"
#include "protocol/ao2/chat.h"
#include "world/area.h"

#include <QJsonDocument>

#include <functional>
#include <utility>

namespace akashi {

CommandListSender::CommandListSender(const CommandRegistry &f_commands, QObject *parent) :
    QObject(parent),
    m_commands(f_commands)
{
    m_timer.setSingleShot(true);
    m_timer.setInterval(0);
    connect(&m_timer, &QTimer::timeout, this, &CommandListSender::sendChanges);
}

void CommandListSender::sendTo(ClientIdentity &f_identity)
{
    if (!m_sent.contains(&f_identity)) {
        connect(&f_identity, &ClientIdentity::areaIdChanged, this, std::bind_front(&CommandListSender::checkPlayer, this, &f_identity));
        connect(&f_identity, &QObject::destroyed, this, &CommandListSender::forget);
    }
    const QStringList l_list = listFor(f_identity);
    m_sent.insert(&f_identity, l_list);
    f_identity.sendPacket(ao2::CommandListToClient{.commands = l_list}.write());
}

void CommandListSender::forget(QObject *f_identity)
{
    // Only the address is used, the rest of it is gone already.
    auto *l_identity = static_cast<ClientIdentity *>(f_identity);
    m_sent.remove(l_identity);
    m_to_check.remove(l_identity);
}

void CommandListSender::checkPlayer(ClientIdentity *f_identity)
{
    if (m_sent.contains(f_identity)) {
        m_to_check.insert(f_identity);
        m_timer.start();
    }
}

void CommandListSender::checkPerson(const ClientPerson &f_person)
{
    for (ClientIdentity *l_identity : f_person.identities) {
        checkPlayer(l_identity);
    }
}

void CommandListSender::checkEverybody()
{
    for (auto l_player = m_sent.keyBegin(); l_player != m_sent.keyEnd(); ++l_player) {
        checkPlayer(*l_player);
    }
}

void CommandListSender::watchArea(Area *f_area)
{
    connect(f_area, &Area::ownersChanged, this, std::bind_front(&CommandListSender::checkArea, this, f_area));
}

void CommandListSender::checkArea(Area *f_area)
{
    for (auto l_player = m_sent.keyBegin(); l_player != m_sent.keyEnd(); ++l_player) {
        if ((*l_player)->areaId() == f_area->id()) {
            checkPlayer(*l_player);
        }
    }
}

void CommandListSender::sendChanges()
{
    const QSet<ClientIdentity *> l_players = std::exchange(m_to_check, {});
    for (ClientIdentity *l_player : l_players) {
        const QStringList l_list = listFor(*l_player);
        if (l_list != m_sent.value(l_player)) {
            m_sent.insert(l_player, l_list);
            l_player->sendPacket(ao2::CommandListToClient{.commands = l_list}.write());
        }
    }
}

QStringList CommandListSender::listFor(const ClientIdentity &f_identity) const
{
    QStringList l_names = m_commands.commandNames();
    l_names.sort();
    QStringList l_list;
    for (const QString &l_name : std::as_const(l_names)) {
        const QJsonObject l_command = m_commands.describe(l_name, std::bind_front(&ClientIdentity::canPerform, &f_identity));
        if (!l_command.isEmpty()) {
            l_list.append(QString::fromUtf8(QJsonDocument(l_command).toJson(QJsonDocument::Compact)));
        }
    }
    return l_list;
}

} // namespace akashi
