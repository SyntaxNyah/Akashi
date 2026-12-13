#pragma once

// Server internals: this can change with any server build. A plugin that
// includes it lists "internals" in its plugin.json and is rebuilt with every
// server.

#include "akashi/library_export.h"

#include <QVariant>

#include <optional>

namespace akashi {

// A value as another type, or nothing when it does not fit. Unlike Qt's own
// conversion it does not turn every unknown text into true or any other text
// into 0. Types besides bool, int, double and string lists become text.
AKASHI_LIBRARY_EXPORT std::optional<QVariant> convertValue(const QVariant &f_value, int f_type_id);

} // namespace akashi
