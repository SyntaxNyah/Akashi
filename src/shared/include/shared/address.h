#pragma once

#include "akashi/library_export.h"

#include <QHostAddress>
#include <QString>

#include <optional>

namespace akashi {

// The public IPv4 address that an IPv6 one carries: one written as IPv6
// (::ffff:1.2.3.4), a 6to4 or Teredo tunnel, or a NAT64 translation. Nothing
// for any other address, because then nobody can tell.
AKASHI_LIBRARY_EXPORT std::optional<QHostAddress> ipv4Inside(const QHostAddress &f_address);

// Who an address belongs to, the same however the person connects: the IPv4
// address where there is one, otherwise the IPv6 network of 64 bits, because
// a device changes the rest as it likes.
AKASHI_LIBRARY_EXPORT QString addressOwner(const QHostAddress &f_address);

} // namespace akashi
