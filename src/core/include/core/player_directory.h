#pragma once

// Server internals: this can change with any server build. A plugin that
// includes it lists "internals" in its plugin.json and is rebuilt with every
// server.

#include "akashi/service.h"
#include "akashi_core_export.h"

#include <QDeadlineTimer>
#include <QHash>
#include <QHostAddress>
#include <QString>
#include <QVector>

namespace akashi {

class ClientIdentity;
class ClientSession;

// The one place that knows who is connected under which ID. It owns the ID
// pool and the client list together, so they can never disagree - the old
// design kept three separate containers in sync by hand, with "free" encoded
// as a null pointer in a pre-filled map. Lookups here are null-safe by
// construction: a free or unknown ID gives nullptr, never a stale pointer,
// and the client list never contains nulls.
//
// An ID belongs to a ClientIdentity. The first one of a client has the ID of
// the client, and a client is found by the ID of any of its identities.
//
// Registered as the "akashi.players" service. ClientSession itself is not
// part of the plugin API; a plugin wraps each pointer in a TargetPlayer
// (core/command_context.h) to read names or send messages. The directory
// lives on the main thread and the sessions in it die on disconnect, so:
// query on the main thread, use the result right away, never store it.
class AKASHI_CORE_EXPORT PlayerDirectory : public Service
{
  public:
    QString serviceId() const override;
    ServiceVersion serviceVersion() const override;

    // How a free ID is picked for a new arrival. LastFreed hands out the
    // most recently freed ID; Lowest always picks the lowest free number.
    // Both give 0, 1, 2, ... on a fresh server.
    enum class IdAssignment
    {
        LastFreed,
        Lowest,
    };

    // Picks the assignment style once - when the server starts or the
    // setting changes - so takeId never re-decides it.
    void setIdAssignment(IdAssignment f_assignment);

    // Prepares f_capacity connection slots, with IDs 0 to f_capacity - 1.
    void setCapacity(int f_capacity);

    // How long a freed ID is not given out again, so that a command typed for
    // the person who just left does not hit a newcomer. When nothing else is
    // left, the one that was freed first goes out early.
    void setIdRest(int f_milliseconds);

    // True when no free ID is left.
    bool isFull() const;

    // Takes a free ID out of the pool, or -1 when full.
    int takeId();

    // Gives an unused ID back, for a connection rejected before it was added.
    void returnId(int f_id);

    // Files an accepted client with all of its identities.
    void addSession(akashi::ClientSession *f_client);
    // Files one more identity of a client that is already here.
    void addIdentity(akashi::ClientIdentity *f_identity);
    // Drops one identity of a client that stays, and gives its ID back.
    void removeIdentity(akashi::ClientIdentity *f_identity);

    // Drops the client with the ID and gives all of its IDs back. Unknown IDs
    // are ignored.
    void removeSession(int f_id);

    // The client with the given ID, or nullptr when that ID is free.
    akashi::ClientSession *sessionById(int f_id) const;
    akashi::ClientIdentity *identityById(int f_id) const;
    // All of them, those of the oldest connection first.
    QList<akashi::ClientIdentity *> identities() const;

    // Every connected client, oldest connection first.
    QVector<akashi::ClientSession *> sessions() const;

    int clientCount() const;
    // How many players there are, counting only those who finished joining. A
    // client can have several.
    int joinedCount() const;

    QList<akashi::ClientSession *> sessionsByIpid(const QString &f_ipid) const;
    QList<akashi::ClientSession *> sessionsByHwid(const QString &f_hwid) const;
    // Every client of one person, who has this address or this hardware id.
    QList<akashi::ClientSession *> clientsOfPerson(const QString &f_ipid, const QString &f_hwid) const;

    // How many players of connected clients share the given IP - an O(1) tally kept
    // as clients are added and removed, so the multiclient-limit check no
    // longer scans every client on each arrival. See addressOwner() for what
    // counts as the same.
    int sameIpCount(const QHostAddress &f_ip) const;

    // Forgets all clients and IDs without deleting anything; the caller
    // owns the objects. Used for the server's shutdown sequence.
    void clear();

  private:
    void freeId(int f_id);
    void endIdRests();
    int takeLastFreedId();
    int takeLowestId();

    QVector<akashi::ClientSession *> m_clients;
    QHash<int, akashi::ClientIdentity *> m_identities;
    QVector<int> m_free_ids; // most recently freed at the back
    struct RestingId
    {
        int id;
        QDeadlineTimer until;
    };
    QList<RestingId> m_resting_ids; // freed first at the front
    int m_id_rest_ms = 0;
    QHash<QString, int> m_ip_counts; // live per-IP connection tally

    // The selected pick function; setIdAssignment replaces it.
    int (PlayerDirectory::*m_take_free_id)() = &PlayerDirectory::takeLastFreedId;
};

} // namespace akashi
