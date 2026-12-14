#pragma once

#include "akashi/action.h"

#include <QString>
#include <QVariantMap>

#include <functional>
#include <variant>

namespace akashi {

// What a rule does. It joins an action the way the functions of a plugin do,
// but only in the areas it is attached to. Empty while the plugin that has the
// rule is not running.
using RuleFunction = std::variant<std::monostate, ActionChange, ActionCheck, ActionDone>;

// Makes the function of a rule from the settings that it was attached with.
template <typename Function>
using RuleFactory = std::function<Function(const QVariantMap &f_settings)>;

// A rule that is attached to an area, or to a floor and so to all its areas.
struct AreaRule
{
    // The action or event it is attached to, like "play_music".
    QString action;
    // What it is called, like "check_free_play".
    QString rule;
    QVariantMap settings;
    // Who attached it: "core", "config", "command" or the id of a plugin.
    QString owner_id;
    RuleFunction function;

    // A setting like "when.channel" limits the rule to actions that have this
    // value.
    bool appliesTo(const QVariantMap &f_values) const
    {
        const QString l_when = QStringLiteral("when.");
        for (auto it = settings.constBegin(); it != settings.constEnd(); ++it) {
            if (it.key().startsWith(l_when) && f_values.value(it.key().mid(l_when.size())).toString() != it.value().toString()) {
                return false;
            }
        }
        return true;
    }
};

} // namespace akashi
