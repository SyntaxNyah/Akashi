#pragma once

#include "akashi_core_export.h"
#include "protocol/packet.h"

#include <QHash>
#include <QMap>
#include <QObject>
#include <QSet>
#include <QString>
#include <QTimer>

#include <functional>

namespace akashi {

class Area;
class ClientIdentity;
class ClientPerson;

// Sends players the lists they asked for, like their commands, and each again
// when it changes. Nobody else gets one, because AO2 clients do not know them.
// The lists are there to show things: each command still checks who runs it.
class AKASHI_CORE_EXPORT ListSender : public QObject
{
    Q_OBJECT

  public:
    // Makes the whole list for one player, as they may see it right now.
    using ListMaker = std::function<Packet(const ClientIdentity &f_identity)>;

    explicit ListSender(QObject *parent = nullptr);

    // The player gets the list now, and every later change of it. Asking again
    // for the same name only sends it again.
    void sendTo(ClientIdentity &f_identity, const QString &f_list, const ListMaker &f_maker);

    // Something happened that can change the lists. They are looked at once the
    // server is done with what it is doing, and only sent when they are different.
    void checkPlayer(ClientIdentity *f_identity);
    void checkPerson(const ClientPerson &f_person);
    void checkArea(int f_area_id);
    void checkEverybody();
    // Who owns an area can do more in it.
    void watchArea(Area *f_area);

  private:
    struct Sent
    {
        ListMaker maker;
        Packet last;
    };

    void forget(QObject *f_identity);
    void sendChanges();

    QHash<ClientIdentity *, QMap<QString, Sent>> m_sent;
    QSet<ClientIdentity *> m_to_check;
    QTimer m_timer;
};

} // namespace akashi
