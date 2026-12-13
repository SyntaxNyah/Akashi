#pragma once

#include <QtGlobal>

// The same switches as akashi/library_export.h, kept here so this library
// needs nothing but Qt.
#if defined(AKASHI_EXPORT_LIBRARIES)
#define PROTOCOL_EXPORT Q_DECL_EXPORT
#elif defined(AKASHI_IMPORT_LIBRARIES)
#define PROTOCOL_EXPORT Q_DECL_IMPORT
#else
#define PROTOCOL_EXPORT
#endif
