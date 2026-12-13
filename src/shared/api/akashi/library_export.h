#pragma once

#include <QtGlobal>

// For everything a library offers. A program that only links the libraries
// needs nothing. One with plugins packs them into itself: it builds them with
// AKASHI_EXPORT_LIBRARIES, and its plugins with AKASHI_IMPORT_LIBRARIES, so
// both use the same copy.
#if defined(AKASHI_EXPORT_LIBRARIES)
#define AKASHI_LIBRARY_EXPORT Q_DECL_EXPORT
#elif defined(AKASHI_IMPORT_LIBRARIES)
#define AKASHI_LIBRARY_EXPORT Q_DECL_IMPORT
#else
#define AKASHI_LIBRARY_EXPORT
#endif
