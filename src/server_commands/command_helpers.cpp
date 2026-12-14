#include "server_commands/command_helpers.h"

#include "akashi/command_context.h"
#include "core/actions/area_actions.h"
#include "core/client_identity.h"
#include "core/client_person.h"
#include "core/moderation_service.h"
#include "core/server_settings.h"
#include "world/area.h"

namespace akashi::commands {

void replyWith(CommandContext &f_context, const Outcome &f_outcome)
{
    if (!f_outcome.text.isEmpty()) {
        f_context.reply(f_outcome.text);
    }
}

Argument onOrOff() { return Argument::yesNo("on").meaning("yes or no, the other way around when left out").orNothing(); }

void toggleSetting(CommandContext &f_context, AreaActions &f_area_actions, const QString &f_setting, const QString &f_answer, const QString &f_on, const QString &f_off)
{
    const bool l_on = f_context.has("on") ? f_context.isYes("on") : !(f_context.area()->settings().*areaSwitches().value(f_setting));
    const Outcome l_outcome = f_area_actions.changeSetting(f_context.identity().actor(), f_context.areaId(), {f_setting, l_on});
    if (l_outcome.is_done && !f_answer.isEmpty()) {
        f_context.reply(f_answer + (l_on ? f_on : f_off));
        return;
    }
    replyWith(f_context, l_outcome);
}

QString moderatorFor(const CommandContext &f_context, const ServerSettings &f_settings, const QString &f_without_accounts)
{
    return f_settings.authType() == AuthType::ADVANCED ? f_context.moderatorName() : f_without_accounts;
}

Person personArgument(CommandContext &f_context) { return f_context.value("person").value<Person>(); }

QString describePerson(const Person &f_person)
{
    if (f_person.ipid.isEmpty()) {
        return "the hardware ID " + f_person.hwid;
    }
    return f_person.name == f_person.ipid ? f_person.ipid : f_person.name + " (IPID " + f_person.ipid + ")";
}

ClientPerson *targetClient(CommandContext &f_context, int f_argument_index)
{
    const auto l_target = f_context.resolveTarget(f_argument_index);
    return l_target ? &l_target->identity().person() : nullptr;
}

} // namespace akashi::commands
