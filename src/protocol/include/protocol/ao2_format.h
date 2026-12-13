#pragma once

#include "protocol/export.h"
#include "protocol/format.h"

namespace akashi {

// The text format of AO2: "MC#song.opus#3#%". Values are separated by #, a
// packet ends with #%, and those characters inside a value are escaped.
class PROTOCOL_EXPORT Ao2Format : public Format
{
  public:
    QList<Packet> read(const QString &f_text) const override;
    QString write(const Packet &f_packet) const override;

    // # becomes <num>, % <percent>, $ <dollar> and & <and>. The evidence list
    // keeps its &, which separates the parts of one item.
    static QString escape(const QString &f_text, bool f_keep_ampersand = false);
    static QString unescape(const QString &f_text);
};

} // namespace akashi
