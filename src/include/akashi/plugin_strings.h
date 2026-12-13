#pragma once

// Compiled into every plugin ahead of its own code; see akashi_pluginapi in
// the CMake file. Nothing has to include it.
//
// Qt's literal macros build strings that point straight into the library
// that holds them. Core keeps strings a plugin hands it - log events,
// setting names, ids - so such a string would point at nothing once the
// plugin is unloaded. Inside a plugin the macros copy instead.
//
// The ""_s and ""_ba operators have the same problem and cannot be replaced
// here: do not use them in a plugin.
#ifdef __cplusplus

#include <QByteArray>
#include <QString>
#include <QStringView>

#undef QStringLiteral
#define QStringLiteral(str) (QStringView(u"" str).toString())

#undef QByteArrayLiteral
#define QByteArrayLiteral(str) (QByteArray("" str, qsizetype(sizeof(str) - 1)))

#endif
