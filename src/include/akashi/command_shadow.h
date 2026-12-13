#pragma once

#include <QString>
#include <QStringList>

#include <functional>

namespace akashi {

class CommandContext;

// A shadow's way forward: invoke it with the (possibly rewritten)
// argument list, and the permission check plus variant selection re-run on those
// arguments before anything deeper executes - a rewrite can never
// smuggle arguments past the check. Not calling it swallows the command.
using CommandNext = std::function<void(const QStringList &)>;

// A shadow over an existing command: it runs in the command's place and
// decides whether, and with what arguments, the wrapped binding
// proceeds. This is the packet-interceptor pattern on the command chain.
using CommandShadowFn = std::function<void(CommandContext &, const CommandNext &)>;

struct CommandShadow
{
    int priority = 0; // higher runs earlier (outermost)
    CommandShadowFn shadow;
    QString owner_id;
};

} // namespace akashi
