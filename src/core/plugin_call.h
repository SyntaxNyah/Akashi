// AI-generated: written by Claude.
#pragma once

#include "akashi/action.h"

#include <QString>

#include <functional>

namespace akashi {

// Runs a function that can be from a plugin. An exception that comes out of it
// goes to the server log, and is the answer. f_who is like "The plugin modbot",
// f_what the action or event.
Refusal callPlugin(const QString &f_who, const QString &f_what, const std::function<Refusal()> &f_call);

// Puts a failure into the server log, and says it in words for a player.
Refusal reportFailure(const QString &f_who, const QString &f_what, const QString &f_error);

inline QString pluginName(const QString &f_id) { return QStringLiteral("The plugin ") + f_id; }
inline QString ruleName(const QString &f_rule) { return QStringLiteral("The area rule ") + f_rule; }

} // namespace akashi
