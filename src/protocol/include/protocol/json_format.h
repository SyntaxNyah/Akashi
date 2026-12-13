#pragma once

#include "protocol/export.h"
#include "protocol/format.h"

namespace akashi {

// The place for the JSON format. It is not written yet: it reads nothing and
// writes nothing, and no connection gets it.
class PROTOCOL_EXPORT JsonFormat : public Format
{
  public:
    QList<Packet> read(const QString &f_text) const override;
    QString write(const Packet &f_packet) const override;
};

} // namespace akashi
