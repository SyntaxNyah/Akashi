#include "server_commands/argument_types.h"

#include "akashi/command_context.h"
#include "commands/command_registry.h"
#include "core/moderation_service.h"
#include "core/scheduler.h"

#include <QDateTime>

namespace akashi::commands {

static ArgumentReading readPerson(const QString &f_text, CommandCall &f_call)
{
    QString l_error;
    const std::optional<Person> l_person = static_cast<CommandContext &>(f_call).findPerson(f_text, l_error);
    return l_person ? ArgumentReading{QVariant::fromValue(*l_person), {}} : ArgumentReading{{}, l_error};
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
    f_registry.addArgumentType(QStringLiteral("person"), QStringLiteral("the ID of a player, a number from /left like L3, an IPID or a hardware ID"), readPerson, QStringLiteral("core"));
    f_registry.addArgumentType(QStringLiteral("until"), QStringLiteral("a time like 1d12h, friday or 01.01.2028 18:00"), readUntil, QStringLiteral("core"));
}

} // namespace akashi::commands
