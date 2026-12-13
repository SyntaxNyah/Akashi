#pragma once

// Server internals: this can change with any server build. A plugin that
// includes it lists "internals" in its plugin.json and is rebuilt with every
// server.

#include "akashi/command_shadow.h"
#include "akashi/service.h"
#include "akashi_core_export.h"
#include "commands/command_registry.h"

#include <QHash>
#include <QList>
#include <QString>

namespace akashi {

// The server's commands, as a service. Plugins can also put functions in front
// of a command here.
class AKASHI_CORE_EXPORT CommandService : public CommandRegistry, public Service
{
  public:
    QString serviceId() const override;
    ServiceVersion serviceVersion() const override;

    // Stacks a shadow over an existing command: higher priority runs
    // earlier, ties keep registration order. The dispatcher checks permissions again on
    // every argument list a shadow hands forward, so a shadow can
    // neither soften nor sharpen the verb it wraps. Shadows pop with
    // their owner, restoring the original binding; an unknown command
    // is refused.
    bool shadowCommand(const QString &f_command_name, int f_priority, CommandShadowFn f_shadow,
                       const QString &f_owner_id = {});

    // The command's shadow stack, outermost first.
    QList<CommandShadow> shadowsOf(const QString &f_command_name) const;

    void unregisterAll(const QString &f_owner_id) override;

  private:
    QHash<QString, QList<CommandShadow>> m_shadows;
};

} // namespace akashi
