#pragma once

#include <QtGlobal>

// Empty for a program that links this library directly. The server packs the
// library into akashi_core, and then its plugins import it from there.
#if defined(akashi_core_EXPORTS)
#define SETTINGS_EXPORT Q_DECL_EXPORT
#elif defined(AKASHI_CORE_SHARED)
#define SETTINGS_EXPORT Q_DECL_IMPORT
#else
#define SETTINGS_EXPORT
#endif
