#pragma once

#include "akashi/argument.h"

#include <QString>

class ServerSettings;

namespace akashi {
class AreaActions;
class ClientPerson;
class CommandContext;
struct Outcome;
struct Person;
}

namespace akashi::commands {

// Tells them why an action was not done, or what it answered.
void replyWith(CommandContext &f_context, const Outcome &f_outcome);

// What a command takes that calls toggleSetting().
Argument onOrOff();
// Turns one of areaSwitches() on or off, as it was typed, or the other way
// around when nothing was. Without an answer the area is told.
void toggleSetting(CommandContext &f_context, AreaActions &f_area_actions, const QString &f_setting, const QString &f_answer = {}, const QString &f_on = {}, const QString &f_off = {});

// The name that a ban or punishment is stored with. Without accounts there is
// only one moderator, who is called f_without_accounts.
QString moderatorFor(const CommandContext &f_context, const ServerSettings &f_settings, const QString &f_without_accounts);

// Who is meant by the argument "person", who need not be here.
Person personArgument(CommandContext &f_context);
QString describePerson(const Person &f_person);

// The client named by its ID in an argument. Tells the caller when there is none.
ClientPerson *targetClient(CommandContext &f_context, int f_argument_index = 0);

} // namespace akashi::commands
