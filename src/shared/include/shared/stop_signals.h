#pragma once

// Server internals: this can change with any server build. A plugin that
// includes it lists "internals" in its plugin.json and is rebuilt with every
// server.

#include "akashi/library_export.h"

namespace akashi {

// Ends QCoreApplication the normal way when the system asks the program to
// stop: Ctrl+C, closing the console window, "kill", "docker stop". Without
// this the program just dies and saves nothing. Asking a second time with
// Ctrl+C or "kill" ends it at once. Call it once, after the QCoreApplication
// is there.
AKASHI_LIBRARY_EXPORT void quitOnStopSignals();

} // namespace akashi
