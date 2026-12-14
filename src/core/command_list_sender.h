#pragma once

#include "akashi_core_export.h"

#include <QHash>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QTimer>

namespace akashi {

class Area;
class ClientIdentity;
class ClientPerson;
class CommandRegistry;

// Sends players the list of commands they can use, and again when it changes.
// Only those who asked for it get one, because AO2 clients do not know it. The
// list is there to help with typing: each command still checks who runs it.
class AKASHI_CORE_EXPORT CommandListSender : public QObject
{
    Q_OBJECT

  public:
    explicit CommandListSender(const CommandRegistry &f_commands, QObject *parent = nullptr);

    // The player gets the list now, and every later change of it.
    void sendTo(ClientIdentity &f_identity);

    // Something happened that can change the list. It is looked at once the
    // server is done with what it is doing, and only sent when it is different.
    void checkPlayer(ClientIdentity *f_identity);
    void checkPerson(const ClientPerson &f_person);
    void checkEverybody();
    // Who owns an area can do more in it.
    void watchArea(Area *f_area);

  private:
    void forget(QObject *f_identity);
    void checkArea(Area *f_area);
    void sendChanges();
    QStringList listFor(const ClientIdentity &f_identity) const;

    const CommandRegistry &m_commands;
    QHash<ClientIdentity *, QStringList> m_sent;
    QSet<ClientIdentity *> m_to_check;
    QTimer m_timer;
};

} // namespace akashi
