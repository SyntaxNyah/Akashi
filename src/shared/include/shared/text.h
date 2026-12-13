#pragma once

// Server internals: this can change with any server build. A plugin that
// includes it lists "internals" in its plugin.json and is rebuilt with every
// server.

#include "akashi/library_export.h"

#include <QString>
#include <QStringList>

#include <optional>

namespace akashi {

// The parts of a list like "one, two,three" without the space around them.
// Empty parts are left out.
AKASHI_LIBRARY_EXPORT QStringList splitList(const QString &f_text, QChar f_separator = QLatin1Char(','));

// The seconds in a duration like "1h30m": numbers with a unit of y, w, d, h,
// m or s each, in any order and case. A year has 365 days. Nothing when the
// text is anything else or the sum is too large.
AKASHI_LIBRARY_EXPORT std::optional<qint64> parseDuration(const QString &f_text);

} // namespace akashi
