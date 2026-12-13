#pragma once

#include "protocol/export.h"
#include "protocol/packet.h"

#include <QList>
#include <QString>

namespace akashi {

// How packets look as text. Every connection has one format for as long as
// it lasts, so players with different formats can share an area.
class PROTOCOL_EXPORT Format
{
  public:
    virtual ~Format() = default;

    // Takes received text apart. One text may carry several packets. Text
    // that cannot be read gives a null packet, so that it still counts
    // towards a message limit.
    virtual QList<Packet> read(const QString &f_text) const = 0;

    // The text to send. Empty when there is nothing to send.
    virtual QString write(const Packet &f_packet) const = 0;
};

} // namespace akashi
