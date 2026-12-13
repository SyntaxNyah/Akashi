#pragma once

// The packets for finding players for a case.
// Each can be read and written, so a server and a client share them. A packet
// that is too short reads as nothing.

#include "protocol/export.h"
#include "protocol/packet.h"

#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

namespace ao2 {

// SETCASE: the roles a player wants to hear about. Empty when a value was no number.
struct PROTOCOL_EXPORT CasingToServer
{
    QList<bool> roles; // defence, prosecution, judge, jury, stenographer

    static std::optional<CasingToServer> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// CASEA: a player looks for others. Empty when a value was no number.
struct PROTOCOL_EXPORT CaseToServer
{
    QString title;
    QList<bool> roles; // defence, prosecution, judge, jury, stenographer

    static std::optional<CaseToServer> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// CASEA: someone is looking for players. Clients want a seventh value.
struct PROTOCOL_EXPORT CaseToClient
{
    QString message;
    QList<bool> roles; // defence, prosecution, judge, jury, stenographer

    static std::optional<CaseToClient> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

} // namespace ao2
