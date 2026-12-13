#pragma once

// Server internals: this can change with any server build. A plugin that
// includes it lists "internals" in its plugin.json and is rebuilt with every
// server.

#include "akashi/library_export.h"

namespace akashi {

// A random number from f_min to f_max, both included. A range
// without any number in it gives f_min.
AKASHI_LIBRARY_EXPORT int randomInt(int f_min, int f_max);

// A random entry of a list, or an empty one when the list has none.
template <typename List>
typename List::value_type randomEntry(const List &f_list)
{
    return f_list.isEmpty() ? typename List::value_type() : f_list.at(randomInt(0, int(f_list.size()) - 1));
}

} // namespace akashi
