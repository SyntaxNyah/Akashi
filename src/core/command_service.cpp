#include "core/command_service.h"

#include <algorithm>
#include <utility>

namespace akashi {

QString CommandService::serviceId() const
{
    return QStringLiteral("akashi.commands");
}

ServiceVersion CommandService::serviceVersion() const
{
    return {1, 0, 0};
}

bool CommandService::shadowCommand(const QString &f_command_name, int f_priority, CommandShadowFn f_shadow,
                                   const QString &f_owner_id)
{
    const auto l_spec = spec(f_command_name);
    if (!l_spec || !f_shadow) {
        return false;
    }
    QList<CommandShadow> &l_stack = m_shadows[l_spec->name.toLower()];
    CommandShadow l_entry{f_priority, std::move(f_shadow), f_owner_id};
    // Insert after equal priorities, so ties keep registration order and
    // a later shadow can never preempt an earlier one at the same rank.
    auto l_pos = std::upper_bound(l_stack.cbegin(), l_stack.cend(), l_entry,
                                  [](const CommandShadow &a, const CommandShadow &b) {
                                      return a.priority > b.priority;
                                  });
    l_stack.insert(l_pos, std::move(l_entry));
    return true;
}

QList<CommandShadow> CommandService::shadowsOf(const QString &f_command_name) const
{
    const auto l_spec = spec(f_command_name);
    return l_spec ? m_shadows.value(l_spec->name.toLower()) : QList<CommandShadow>();
}

void CommandService::unregisterAll(const QString &f_owner_id)
{
    CommandRegistry::unregisterAll(f_owner_id);
    // A command that is gone takes the functions in front of it along, so a
    // later one with the same name starts without them.
    m_shadows.removeIf([this](const std::pair<const QString &, QList<CommandShadow> &> &f_item) { return !contains(f_item.first); });
    removeOwnedFromLists(m_shadows, f_owner_id);
}

} // namespace akashi
