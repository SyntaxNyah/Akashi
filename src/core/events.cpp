// AI-generated: written by Claude.
#include "core/events.h"

#include "core/plugin_call.h"
#include "world/area.h"
#include "world/world.h"

#include <algorithm>

namespace akashi {

Events::Events(const World &f_world) :
    m_world(f_world)
{}

QString Events::serviceId() const { return QStringLiteral("akashi.events"); }
ServiceVersion Events::serviceVersion() const { return {1, 0, 0}; }
void Events::unregisterAll(const QString &f_owner_id) { removeOwnedBy(m_observers, f_owner_id); }

QStringList Events::names()
{
    return {BanIssuedEvent::id, ConfigReloadedEvent::id, EnteredAreaEvent::id, KickIssuedEvent::id, LeftAreaEvent::id, ModcallEvent::id, PlayerDisconnectedEvent::id};
}

bool Events::addObserver(const QString &f_event, int f_order, ActionDone f_function, const QString &f_owner)
{
    if (!f_function || f_event.isEmpty()) {
        return false;
    }
    insertByOrder(m_observers, {f_event, f_order, std::move(f_function), f_owner, ++m_last_id});
    return true;
}

void Events::tell(const QString &f_event, const Actor &f_actor, const Area *f_area, const QVariantMap &f_values) const
{
    const ActionInfo l_info{f_event, f_actor, f_area ? f_area->id() : -1, f_values, f_values};
    const auto l_call = [&l_info](const QString &f_who, const ActionDone &f_function) {
        callPlugin(f_who, l_info.action, [&]() -> Refusal {
            f_function(l_info);
            return std::nullopt;
        });
    };
    const QVector<AreaRule> l_rules = f_area ? m_world.rulesFor(*f_area, l_info) : QVector<AreaRule>();
    for (const AreaRule &l_rule : l_rules) {
        if (const auto *l_function = std::get_if<ActionDone>(&l_rule.function)) {
            l_call(ruleName(l_rule.rule), *l_function);
        }
    }
    // An observer can add others while it is called, which then start with the
    // next event, or stop a plugin, whose observers must not be called again.
    const QList<Observer> l_observers = m_observers;
    for (const Observer &l_observer : l_observers) {
        if (l_observer.event == f_event && std::ranges::find(m_observers, l_observer.id, &Observer::id) != m_observers.end()) {
            l_call(pluginName(l_observer.owner_id), l_observer.function);
        }
    }
}

} // namespace akashi
