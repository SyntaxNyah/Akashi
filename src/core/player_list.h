#pragma once

#include "akashi_core_export.h"
#include "protocol/ao2/names.h"
#include "protocol/packet.h"

#include <QList>
#include <QObject>
#include <QString>

namespace akashi {
class ClientIdentity;
}

// Keeps the player list of every client up to date. Each ClientIdentity has an
// entry of its own.
class AKASHI_CORE_EXPORT PlayerList : public QObject
{
  public:
    explicit PlayerList(QObject *parent = nullptr);
    virtual ~PlayerList();

    void addIdentity(akashi::ClientIdentity *f_identity);
    void removeIdentity(akashi::ClientIdentity *f_identity);

    // Drops every tracked player without broadcasting a removal. Server
    // shutdown deletes the sessions with their identities, so this has to let
    // go of them first.
    void clear();

  private:
    QList<akashi::ClientIdentity *> m_identities;

    // Delivers one packet to every watching person once - a session with
    // several characters still receives a single copy.
    void sendToSessions(const akashi::Packet &f_packet);

  private Q_SLOTS:
    void notifyNameChanged(const QString &f_name);
    void notifyCharacterChanged(const QString &f_character);
    void notifyShownameChanged(const QString &f_showname);
    void notifyAreaIdChanged(int f_area_id);
};
