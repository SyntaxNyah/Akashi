#pragma once

#include "akashi/command_spec.h"
#include "shared/owned_registry.h"

#include <QHash>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVariant>

#include <functional>
#include <optional>

class QThread;

namespace akashi {

// What became of a typed argument: its value, or why it makes no sense.
struct ArgumentReading
{
    QVariant value;
    QString error;
};
// A value worth offering for an argument, and what it stands for where the
// value does not say it, like the name of an area for its number.
struct ArgumentValue
{
    QString value;
    QString meaning = {};
};

// Where a command belongs when a program shows them all. The icon is the name
// of a picture, like "dice", and the section is the heading above some groups.
struct CommandGroup
{
    QString title;
    QString icon = {};
    QString section = {};
};

using ArgumentReader = std::function<ArgumentReading(const QString &f_text, CommandCall &f_call)>;

// The commands of a program. Checks what was typed against what a command
// asks for, and runs it.
class AKASHI_LIBRARY_EXPORT CommandRegistry : public OwnedRegistry
{
  public:
    CommandRegistry();

    // Adds a type for Argument::of(). f_description goes into the help, like
    // "the ID of a player".
    bool addArgumentType(const QString &f_type, const QString &f_description, ArgumentReader f_reader, const QString &f_owner_id = {});

    // Adds a list for Argument::from(). f_values is asked each time.
    bool addArgumentList(const QString &f_list, std::function<QList<ArgumentValue>()> f_values, const QString &f_owner_id = {});

    enum class Problem
    {
        None,
        UnknownCommand,
        NotAllowed,
        WrongArguments,
    };

    struct Prepared
    {
        Problem problem = Problem::None;
        QString message; // what is wrong, for whoever typed it
        CommandHandler handler;
    };

    // Everything before the command runs: finds it, checks the permissions and
    // the arguments, and puts the values into the call.
    Prepared prepare(CommandCall &f_call) const;

    // Prepares and runs the command the call names. Replies with what is wrong
    // and returns false when it cannot run.
    bool run(CommandCall &f_call) const;

    // The arguments with stars over everything that must not be in a log.
    QStringList withoutSecrets(const QString &f_command_name, const QStringList &f_arguments) const;

    // Usage, description and what each argument is. Empty for an unknown command.
    QString help(const QString &f_command_name) const;

    // What a program needs to help somebody type a command: name, aliases,
    // description, group and forms. A form has a usage, a description and arguments.
    // An argument has a name, type and description, and where they apply
    // optional, rest, secret, default, min, max, choices with their meanings,
    // and the name of the list. The type is
    // text, number, yes_no, choice, duration or one from addArgumentType().
    // Only has the forms that f_can_perform allows, and is empty without any.
    QJsonObject describe(const QString &f_command_name, const std::function<bool(const QString &)> &f_can_perform) const;

    bool registerCommand(const CommandSpec &f_spec, CommandHandler f_handler,
                         const QString &f_owner_id = {});

    // Registers a command whose forms live in spec.variants; every variant
    // must carry an id and a handler.
    bool registerCommand(const CommandSpec &f_spec, const QString &f_owner_id);

    // Adds another form to an existing variant-based command. Refuses
    // unknown commands, duplicate ids, argument windows a declared form
    // already covers, and commands without variants (their single handler
    // would become unreachable).
    bool registerVariant(const QString &f_command_name, const CommandVariant &f_variant,
                         const QString &f_owner_id = {});

    // Puts every command that is in no group yet into this one.
    void groupNewCommands(const CommandGroup &f_group);

    void unregisterAll(const QString &f_owner_id) override;

    std::optional<CommandSpec> spec(const QString &f_command_name) const;
    CommandHandler handler(const QString &f_command_name) const;
    QStringList commandNames() const;
    // By group, in the order the groups came, and by name in each of them.
    QStringList namesByGroup() const;
    bool contains(const QString &f_command_name) const;

    // True when any form of the command is open to a caller whose
    // permissions f_can_perform answers for; false for unknown commands.
    // /commands and /help list through this so they mirror the dispatcher.
    bool canUse(const QString &f_command, const std::function<bool(const QString &)> &f_can_perform) const;

    // Applies command_extensions.json. The validator answers whether a
    // permission name exists; an override naming an unknown permission is
    // skipped loudly instead of loading a broken requirement. A "+" joins the
    // members of an all-of group: "gamemaster+kick ban" reads as
    // (gamemaster AND kick) OR ban.
    void applyExtensions(const QString &f_path, const std::function<bool(const QString &)> &f_known_permission = {});

  private:
    struct Entry
    {
        CommandSpec spec;
        CommandHandler handler;
        QString owner_id;
        int group = -1; // in m_groups
    };

    struct ArgumentList
    {
        std::function<QList<ArgumentValue>()> values;
        QString owner_id;
    };

    struct ArgumentType
    {
        QString description;
        ArgumentReader reader;
        QString owner_id;
    };

    // Works out the fields of a command or variant that follow from its
    // arguments. False when they make no sense.
    bool complete(const QString &f_command_name, const QList<Argument> &f_arguments, int &f_min_args, QString &f_usage) const;
    bool complete(const QString &f_command_name, CommandVariant &f_variant) const;
    QString describe(const Argument &f_argument) const;
    QJsonObject describeForm(const QString &f_usage, const QString &f_description, const QList<Argument> &f_arguments) const;
    ArgumentReading read(const Argument &f_argument, const QString &f_text, CommandCall &f_call) const;
    ArgumentReading readOne(const Argument &f_argument, const QString &f_text, CommandCall &f_call) const;

    QString resolve(const QString &f_name) const;

    QHash<QString, Entry> m_entries;
    QList<CommandGroup> m_groups;
    QHash<QString, QString> m_aliases;
    QHash<QString, ArgumentType> m_argument_types;
    QHash<QString, ArgumentList> m_argument_lists;
    QThread *m_owner_thread;
};

} // namespace akashi
