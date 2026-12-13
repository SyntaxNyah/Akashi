#include "server_commands/argument_types.h"

#include "akashi/command_context.h"
#include "commands/command_registry.h"
#include "core/player_directory.h"
#include "core/scheduler.h"
#include "core/server_parts.h"

#include <QDateTime>

namespace akashi::commands {

static ArgumentReading readPlayer(const QString &f_text, CommandCall &f_call)
{
    bool l_is_number = false;
    const int l_id = f_text.toInt(&l_is_number);
    if (!l_is_number) {
        return {{}, QStringLiteral("That does not look like a valid ID.")};
    }
    if (!static_cast<CommandContext &>(f_call).parts().players->identityById(l_id)) {
        return {{}, QStringLiteral("No client with ID %1 found.").arg(f_text)};
    }
    return {l_id, {}};
}

static ArgumentReading readUntil(const QString &f_text, CommandCall &)
{
    const std::optional<QDateTime> l_until = parseWhen(f_text, QDateTime::currentDateTime());
    if (!l_until) {
        return {{}, QStringLiteral("Could not read \"%1\" as a time. Use a duration like 1d12h30m, a weekday, or a date like 01.01.2028 18:00.").arg(f_text)};
    }
    return {*l_until, {}};
}

void registerArgumentTypes(CommandRegistry &f_registry)
{
    f_registry.addArgumentType(QStringLiteral("player"), QStringLiteral("the ID of a player"), readPlayer, QStringLiteral("core"));
    f_registry.addArgumentType(QStringLiteral("until"), QStringLiteral("a time like 1d12h, friday or 01.01.2028 18:00"), readUntil, QStringLiteral("core"));
}

} // namespace akashi::commands
