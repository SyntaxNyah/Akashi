#pragma once

#include "protocol/packet.h"

#include <QString>

// How single values look inside an AO2 packet.
namespace ao2 {

// The number at a position, or the fallback when there is none.
inline int number(const akashi::Packet &f_packet, int f_index, int f_fallback)
{
    bool l_ok = false;
    const int l_number = f_packet.field(f_index).toInt(&l_ok);
    return l_ok ? l_number : f_fallback;
}

inline QString flag(bool f_value)
{
    return f_value ? QStringLiteral("1") : QStringLiteral("0");
}

} // namespace ao2
