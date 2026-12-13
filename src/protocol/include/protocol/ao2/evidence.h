#pragma once

// The packets about evidence.
// Each can be read and written, so a server and a client share them. A packet
// that is too short reads as nothing.

#include "protocol/export.h"
#include "protocol/packet.h"

#include <QList>
#include <QString>

#include <optional>

namespace ao2 {

// One piece of evidence.
struct PROTOCOL_EXPORT Evidence
{
    QString name;
    QString description;
    QString image;

    // The evidence list packs all three parts into one value, separated by &.
    // Every part is escaped on its own, so an & inside a part stays there.
    QString toValue() const;
    static Evidence fromValue(const QString &f_value);
};

// PE: the client adds a piece of evidence.
struct PROTOCOL_EXPORT EvidenceAddToServer
{
    Evidence evidence;

    static std::optional<EvidenceAddToServer> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// EE: the client rewrites a piece of evidence. The index counts in the list
// this client sees; -1 stands for a value that was no number.
struct PROTOCOL_EXPORT EvidenceEditToServer
{
    int index = -1;
    Evidence evidence;

    static std::optional<EvidenceEditToServer> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// DE: the client removes a piece of evidence. The index counts in the list
// this client sees; -1 stands for a value that was no number.
struct PROTOCOL_EXPORT EvidenceDeleteToServer
{
    int index = -1;

    static std::optional<EvidenceDeleteToServer> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// LE: all the evidence this client may see.
struct PROTOCOL_EXPORT EvidenceListToClient
{
    QList<Evidence> evidence;

    static std::optional<EvidenceListToClient> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

} // namespace ao2
