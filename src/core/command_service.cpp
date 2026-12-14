#include "core/command_service.h"

#include "core/client_identity.h"

#include <QPointer>

#include <algorithm>
#include <utility>

namespace akashi {

CommandService::CommandService(const CommandContext::Parts &f_parts) :
    m_parts(f_parts)
{
    m_parts.commands = this;
}

CommandContext CommandService::contextFor(ClientIdentity &f_caller, const QString &f_command, const QStringList &f_arguments) const
{
    return CommandContext(f_caller, m_parts, f_arguments, f_command);
}

QString CommandService::serviceId() const
{
    return QStringLiteral("akashi.commands");
}

ServiceVersion CommandService::serviceVersion() const
{
    return {1, 0, 0};
}

void CommandService::runFor(ClientIdentity &f_caller, const QString &f_command, const QStringList &f_arguments) const
{
    runFrom(f_caller, f_command, f_arguments, shadowsOf(f_command));
}

void CommandService::runFrom(ClientIdentity &f_caller, const QString &f_command, const QStringList &f_arguments, QList<CommandShadow> f_shadows) const
{
    CommandContext l_context = contextFor(f_caller, f_command, f_arguments);
    if (f_shadows.isEmpty()) {
        run(l_context);
        return;
    }

    // Checked in front of every function, so one that hands on other arguments
    // cannot get around the permissions or the checks.
    const Prepared l_prepared = prepare(l_context);
    if (l_prepared.problem != Problem::None) {
        l_context.reply(l_prepared.message);
        return;
    }
    const CommandShadow l_shadow = f_shadows.takeFirst();
    l_shadow.shadow(l_context, [this, l_caller = QPointer(&f_caller), f_command, f_shadows](const QStringList &f_rewritten) {
        // A plugin can go on later, when they may have left.
        if (l_caller) {
            runFrom(*l_caller, f_command, f_rewritten, f_shadows);
        }
    });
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
