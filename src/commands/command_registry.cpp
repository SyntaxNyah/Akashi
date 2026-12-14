#include "commands/command_registry.h"

#include "shared/files.h"
#include "shared/text.h"
#include "shared/thread_assert.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QLoggingCategory>

#include <algorithm>
#include <limits>
#include <utility>

Q_LOGGING_CATEGORY(commandsLibrary, "akashi.commands")

namespace akashi {

CommandRegistry::CommandRegistry() :
    m_owner_thread(QThread::currentThread())
{}

bool CommandRegistry::addArgumentType(const QString &f_type, const QString &f_description, ArgumentReader f_reader, const QString &f_owner_id)
{
    AKASHI_ASSERT_OWNER_THREAD();
    if (m_argument_types.contains(f_type) || !f_reader) {
        return false;
    }
    m_argument_types.insert(f_type, {f_description, std::move(f_reader), f_owner_id});
    return true;
}

bool CommandRegistry::addArgumentList(const QString &f_list, std::function<QList<ArgumentValue>()> f_values, const QString &f_owner_id)
{
    AKASHI_ASSERT_OWNER_THREAD();
    if (m_argument_lists.contains(f_list) || !f_values) {
        return false;
    }
    m_argument_lists.insert(f_list, {std::move(f_values), f_owner_id});
    return true;
}

bool CommandRegistry::complete(const QString &f_command_name, const QList<Argument> &f_arguments, int &f_min_args, QString &f_usage) const
{
    const auto l_refuse = [&f_command_name](const QString &f_argument, const char *f_reason) {
        qCWarning(commandsLibrary) << "Refused the command" << f_command_name << "- its argument" << f_argument << f_reason;
        return false;
    };

    QString l_usage = QLatin1Char('/') + f_command_name;
    QStringList l_names;
    int l_needed = 0;
    for (const Argument &l_argument : f_arguments) {
        if (l_names.contains(l_argument.name)) {
            return l_refuse(l_argument.name, "is there twice");
        }
        if (!l_argument.can_be_left_out && l_needed < l_names.size()) {
            return l_refuse(l_argument.name, "is behind one that can be left out");
        }
        if (l_argument.takes_the_rest && &l_argument != &f_arguments.constLast()) {
            return l_refuse(l_argument.name, "takes the rest of the line but is not the last one");
        }
        if (l_argument.kind == Argument::Kind::Custom && !m_argument_types.contains(l_argument.type)) {
            return l_refuse(l_argument.name, "has an unknown type");
        }
        l_names.append(l_argument.name);
        l_needed += l_argument.can_be_left_out ? 0 : 1;
        l_usage += QLatin1Char(' ') + l_argument.usage();
    }
    if (!f_arguments.isEmpty()) {
        f_min_args = l_needed;
    }
    // Without a description the usage is only known when there are none.
    if (f_usage.isEmpty() && (!f_arguments.isEmpty() || f_min_args == 0)) {
        f_usage = l_usage;
    }
    return true;
}

bool CommandRegistry::complete(const QString &f_command_name, CommandVariant &f_variant) const
{
    if (f_variant.arguments.isEmpty()) {
        return true;
    }
    f_variant.max_args = f_variant.arguments.constLast().takes_the_rest ? -1 : int(f_variant.arguments.size());
    return complete(f_command_name, f_variant.arguments, f_variant.min_args, f_variant.usage);
}

static void hideSecrets(CommandSpec &f_spec, const QList<Argument> &f_arguments)
{
    for (int i = 0; i < f_arguments.size(); i++) {
        if (f_arguments.at(i).is_secret && (f_spec.sensitive_args_from < 0 || i < f_spec.sensitive_args_from)) {
            f_spec.sensitive_args_from = i;
        }
    }
}

QStringList CommandRegistry::withoutSecrets(const QString &f_command_name, const QStringList &f_arguments) const
{
    const auto l_spec = spec(f_command_name);
    QStringList l_arguments = f_arguments;
    if (l_spec && l_spec->sensitive_args_from >= 0) {
        for (int i = l_spec->sensitive_args_from; i < l_arguments.size(); i++) {
            l_arguments[i] = QStringLiteral("***");
        }
    }
    return l_arguments;
}

QString CommandRegistry::describe(const Argument &f_argument) const
{
    if (!f_argument.description.isEmpty()) {
        return f_argument.description;
    }
    const bool l_has_smallest = f_argument.smallest != std::numeric_limits<int>::min();
    const bool l_has_largest = f_argument.largest != std::numeric_limits<int>::max();
    switch (f_argument.kind) {
    case Argument::Kind::Text:
        return QStringLiteral("a text");
    case Argument::Kind::Number:
        if (l_has_smallest && l_has_largest) {
            return QStringLiteral("a whole number from %1 to %2").arg(f_argument.smallest).arg(f_argument.largest);
        }
        if (l_has_smallest) {
            return QStringLiteral("a whole number, %1 or more").arg(f_argument.smallest);
        }
        if (l_has_largest) {
            return QStringLiteral("a whole number, %1 or less").arg(f_argument.largest);
        }
        return QStringLiteral("a whole number");
    case Argument::Kind::YesNo:
        return QStringLiteral("yes or no");
    case Argument::Kind::Choice:
        return QStringLiteral("one of these: ") + f_argument.choices.join(QStringLiteral(", "));
    case Argument::Kind::Duration:
        return QStringLiteral("a time span like 1d12h or 30m");
    case Argument::Kind::Custom:
        break;
    }
    return m_argument_types.value(f_argument.type).description;
}

ArgumentReading CommandRegistry::read(const Argument &f_argument, const QString &f_text, CommandCall &f_call) const
{
    if (f_argument.separator.isEmpty()) {
        return readOne(f_argument, f_text, f_call);
    }
    QVariantList l_values;
    const QStringList l_parts = f_text.split(f_argument.separator);
    for (const QString &l_part : l_parts) {
        if (l_part.trimmed().isEmpty()) {
            continue;
        }
        const ArgumentReading l_reading = readOne(f_argument, l_part.trimmed(), f_call);
        if (!l_reading.error.isEmpty()) {
            return l_reading;
        }
        l_values.append(l_reading.value);
    }
    if (l_values.isEmpty()) {
        return {{}, QStringLiteral("The %1 is missing.").arg(f_argument.name)};
    }
    return {l_values, {}};
}

ArgumentReading CommandRegistry::readOne(const Argument &f_argument, const QString &f_text, CommandCall &f_call) const
{
    switch (f_argument.kind) {
    case Argument::Kind::Text:
        return {f_text, {}};
    case Argument::Kind::Number:
    {
        bool l_is_number = false;
        const int l_number = f_text.toInt(&l_is_number);
        if (l_is_number && l_number >= f_argument.smallest && l_number <= f_argument.largest) {
            return {l_number, {}};
        }
        break;
    }
    case Argument::Kind::YesNo:
    {
        static const QStringList s_yes{QStringLiteral("yes"), QStringLiteral("on"), QStringLiteral("true"), QStringLiteral("1")};
        static const QStringList s_no{QStringLiteral("no"), QStringLiteral("off"), QStringLiteral("false"), QStringLiteral("0")};
        const QString l_text = f_text.toLower();
        if (s_yes.contains(l_text) || s_no.contains(l_text)) {
            return {s_yes.contains(l_text), {}};
        }
        break;
    }
    case Argument::Kind::Choice:
    {
        const auto l_plain = [](const QString &f_choice) { return f_choice.toLower().remove(QLatin1Char('_')); };
        for (const QString &l_choice : f_argument.choices) {
            // hiddencm is as good as hidden_cm.
            if (l_plain(l_choice) == l_plain(f_text)) {
                return {l_choice, {}};
            }
        }
        break;
    }
    case Argument::Kind::Duration:
        if (const std::optional<qint64> l_seconds = parseDuration(f_text)) {
            return {*l_seconds, {}};
        }
        break;
    case Argument::Kind::Custom:
        if (const ArgumentReader l_reader = m_argument_types.value(f_argument.type).reader) {
            return l_reader(f_text, f_call);
        }
        // Whoever added the type is gone.
        return {{}, QStringLiteral("This command does not work right now.")};
    }
    return {{}, QStringLiteral("\"%1\" does not fit: %2 has to be %3.").arg(f_text, f_argument.name, describe(f_argument))};
}

CommandRegistry::Prepared CommandRegistry::prepare(CommandCall &f_call) const
{
    AKASHI_ASSERT_OWNER_THREAD();
    const auto l_entry = m_entries.constFind(resolve(f_call.m_command_name));
    if (l_entry == m_entries.constEnd()) {
        return {Problem::UnknownCommand, QStringLiteral("Invalid command."), {}};
    }
    const CommandSpec &l_spec = l_entry->spec;
    const QStringList &l_typed = f_call.m_arguments;
    f_call.m_command_name = l_spec.name;
    f_call.m_values.clear();

    const auto l_wrong = [](const QString &f_message, const QString &f_usage) {
        QString l_message = f_message;
        if (!f_usage.isEmpty()) {
            l_message += QStringLiteral("\nThe expected syntax for this command is:\n") + f_usage;
        }
        return Prepared{Problem::WrongArguments, l_message, {}};
    };

    // With variants, the number of arguments decides which one is meant.
    const CommandVariant *l_variant = l_spec.match(l_typed.size());
    if (!l_spec.variants.isEmpty() && !l_variant) {
        return l_wrong(QStringLiteral("Invalid command syntax."), l_spec.usage);
    }

    const RequiredPermissions &l_required = l_variant ? l_variant->permissions : l_spec.permissions;
    if (!l_required.passes([&f_call](const QString &f_permission) { return f_call.canPerform(f_permission); })) {
        return {Problem::NotAllowed, QStringLiteral("You do not have permission to use that command."), {}};
    }

    const QList<Argument> &l_arguments = l_variant ? l_variant->arguments : l_spec.arguments;
    const QString &l_usage = l_variant ? l_variant->usage : l_spec.usage;
    if (l_arguments.isEmpty()) {
        if (!l_variant && l_typed.size() < l_spec.min_args) {
            return l_wrong(QStringLiteral("Invalid command syntax."), l_usage);
        }
    }
    else if (l_typed.size() > l_arguments.size() && !l_arguments.constLast().takes_the_rest) {
        return l_wrong(QStringLiteral("Too many arguments."), l_usage);
    }

    // First all that are missing, so a half-typed command gets its usage
    // instead of a complaint about the part that is there.
    for (int i = l_typed.size(); i < l_arguments.size(); i++) {
        const Argument &l_argument = l_arguments.at(i);
        if (!l_argument.can_be_left_out) {
            return l_wrong(QStringLiteral("The %1 is missing.").arg(l_argument.name), l_usage);
        }
        if (l_argument.default_value.isValid()) {
            f_call.m_values.insert(l_argument.name, l_argument.default_value);
        }
    }
    for (int i = 0; i < qMin(l_typed.size(), l_arguments.size()); i++) {
        const Argument &l_argument = l_arguments.at(i);
        const QString l_text = l_argument.takes_the_rest ? QStringList(l_typed.mid(i)).join(QLatin1Char(' ')) : l_typed.at(i);
        const ArgumentReading l_reading = read(l_argument, l_text, f_call);
        if (!l_reading.error.isEmpty()) {
            return {Problem::WrongArguments, l_reading.error, {}};
        }
        f_call.m_values.insert(l_argument.name, l_reading.value);
    }
    return {Problem::None, {}, l_variant ? l_variant->handler : l_entry->handler};
}

bool CommandRegistry::run(CommandCall &f_call) const
{
    // Holds a copy of the handler, because a command may remove itself.
    const Prepared l_prepared = prepare(f_call);
    if (l_prepared.problem != Problem::None) {
        f_call.reply(l_prepared.message);
        return false;
    }
    l_prepared.handler(f_call);
    return true;
}

QString CommandRegistry::help(const QString &f_command_name) const
{
    const auto l_spec = spec(f_command_name);
    if (!l_spec) {
        return {};
    }
    QString l_text = l_spec->usage.isEmpty() ? QLatin1Char('/') + l_spec->name : l_spec->usage;
    l_text += QLatin1Char('\n') + (l_spec->description.isEmpty() ? QStringLiteral("No details available.") : l_spec->description);

    const auto l_describe_all = [this, &l_text](const QList<Argument> &f_arguments) {
        for (const Argument &l_argument : f_arguments) {
            l_text += QStringLiteral("\n  %1: %2").arg(l_argument.name, describe(l_argument));
            if (l_argument.default_value.isValid()) {
                l_text += QStringLiteral("; %1 when left out").arg(l_argument.default_value.toString());
            }
            else if (l_argument.can_be_left_out) {
                l_text += QStringLiteral("; can be left out");
            }
        }
    };
    if (l_spec->variants.isEmpty()) {
        l_describe_all(l_spec->arguments);
    }
    for (const CommandVariant &l_variant : l_spec->variants) {
        if (l_variant.usage.isEmpty()) {
            continue;
        }
        l_text += QStringLiteral("\n  ") + l_variant.usage;
        if (!l_variant.description.isEmpty()) {
            l_text += QStringLiteral(" - ") + l_variant.description;
        }
        if (!l_variant.permissions.isEmpty()) {
            l_text += QStringLiteral(" [") + l_variant.permissions.describe() + QLatin1Char(']');
        }
    }
    if (!l_spec->escalates_to.isEmpty()) {
        l_text += QStringLiteral("\nNeeds ") + l_spec->escalates_to;
        if (!l_spec->escalates_when.isEmpty()) {
            l_text += QStringLiteral(" when ") + l_spec->escalates_when;
        }
        l_text += QLatin1Char('.');
    }
    if (!l_spec->target_immune_if.isEmpty()) {
        l_text += QStringLiteral("\nCannot target holders of ") + l_spec->target_immune_if + QLatin1Char('.');
    }
    return l_text;
}

static QString typeName(const Argument &f_argument)
{
    switch (f_argument.kind) {
    case Argument::Kind::Text:
        return QStringLiteral("text");
    case Argument::Kind::Number:
        return QStringLiteral("number");
    case Argument::Kind::YesNo:
        return QStringLiteral("yes_no");
    case Argument::Kind::Choice:
        return QStringLiteral("choice");
    case Argument::Kind::Duration:
        return QStringLiteral("duration");
    case Argument::Kind::Custom:
        break;
    }
    return f_argument.type;
}

QJsonObject CommandRegistry::describeForm(const QString &f_usage, const QString &f_description, const QList<Argument> &f_arguments) const
{
    QJsonArray l_arguments;
    for (const Argument &l_argument : f_arguments) {
        QJsonObject l_object{{QStringLiteral("name"), l_argument.name},
                             {QStringLiteral("type"), typeName(l_argument)},
                             {QStringLiteral("description"), describe(l_argument)}};
        if (l_argument.can_be_left_out) {
            l_object.insert(QStringLiteral("optional"), true);
        }
        if (l_argument.takes_the_rest) {
            l_object.insert(QStringLiteral("rest"), true);
        }
        if (!l_argument.separator.isEmpty()) {
            l_object.insert(QStringLiteral("separator"), l_argument.separator);
        }
        if (l_argument.is_secret) {
            l_object.insert(QStringLiteral("secret"), true);
        }
        if (l_argument.default_value.isValid()) {
            l_object.insert(QStringLiteral("default"), l_argument.default_value.toString());
        }
        QStringList l_choices = l_argument.choices;
        QStringList l_meanings;
        if (!l_argument.list.isEmpty()) {
            l_object.insert(QStringLiteral("list"), l_argument.list);
            const auto l_list = m_argument_lists.constFind(l_argument.list);
            const QList<ArgumentValue> l_values = l_list == m_argument_lists.constEnd() ? QList<ArgumentValue>() : l_list->values();
            l_meanings.fill(QString(), l_choices.size());
            for (const ArgumentValue &l_value : l_values) {
                l_choices.append(l_value.value);
                l_meanings.append(l_value.meaning);
            }
        }
        if (!l_choices.isEmpty()) {
            l_object.insert(QStringLiteral("choices"), QJsonArray::fromStringList(l_choices));
        }
        if (!l_meanings.join(QString()).isEmpty()) {
            l_object.insert(QStringLiteral("meanings"), QJsonArray::fromStringList(l_meanings));
        }
        if (l_argument.smallest != std::numeric_limits<int>::min()) {
            l_object.insert(QStringLiteral("min"), l_argument.smallest);
        }
        if (l_argument.largest != std::numeric_limits<int>::max()) {
            l_object.insert(QStringLiteral("max"), l_argument.largest);
        }
        l_arguments.append(l_object);
    }
    QJsonObject l_form{{QStringLiteral("usage"), f_usage}, {QStringLiteral("arguments"), l_arguments}};
    if (!f_description.isEmpty()) {
        l_form.insert(QStringLiteral("description"), f_description);
    }
    return l_form;
}

QJsonObject CommandRegistry::describe(const QString &f_command_name, const std::function<bool(const QString &)> &f_can_perform) const
{
    const auto l_spec = spec(f_command_name);
    if (!l_spec) {
        return {};
    }
    QJsonArray l_forms;
    if (l_spec->variants.isEmpty() && l_spec->permissions.passes(f_can_perform)) {
        l_forms.append(describeForm(l_spec->usage, {}, l_spec->arguments));
    }
    for (const CommandVariant &l_variant : l_spec->variants) {
        if (l_variant.permissions.passes(f_can_perform)) {
            l_forms.append(describeForm(l_variant.usage, l_variant.description, l_variant.arguments));
        }
    }
    if (l_forms.isEmpty()) {
        return {};
    }
    QJsonObject l_command{{QStringLiteral("name"), l_spec->name},
                          {QStringLiteral("aliases"), QJsonArray::fromStringList(l_spec->aliases)},
                          {QStringLiteral("description"), l_spec->description},
                          {QStringLiteral("forms"), l_forms}};
    if (const int l_group = m_entries.value(resolve(f_command_name)).group; l_group >= 0) {
        const CommandGroup &l_place = m_groups.at(l_group);
        l_command.insert(QStringLiteral("group"), l_place.title);
        l_command.insert(QStringLiteral("icon"), l_place.icon);
        l_command.insert(QStringLiteral("section"), l_place.section);
    }
    return l_command;
}

bool CommandRegistry::registerCommand(const CommandSpec &f_spec, CommandHandler f_handler,
                                      const QString &f_owner_id)
{
    AKASHI_ASSERT_OWNER_THREAD();
    const QString l_key = f_spec.name.toLower();
    if (m_entries.contains(l_key) || m_aliases.contains(l_key)) {
        return false;
    }

    for (const QString &l_alias : f_spec.aliases) {
        const QString l_alias_key = l_alias.toLower();
        if (m_entries.contains(l_alias_key) || m_aliases.contains(l_alias_key)) {
            return false;
        }
    }

    Entry l_entry{f_spec, std::move(f_handler), f_owner_id};
    CommandSpec &l_spec = l_entry.spec;
    if (l_spec.variants.isEmpty()) {
        if (!complete(l_spec.name, l_spec.arguments, l_spec.min_args, l_spec.usage)) {
            return false;
        }
        hideSecrets(l_spec, l_spec.arguments);
    }
    QStringList l_usages;
    for (CommandVariant &l_variant : l_spec.variants) {
        if (l_variant.id.isEmpty() || !l_variant.handler || !complete(l_spec.name, l_variant)) {
            return false;
        }
        hideSecrets(l_spec, l_variant.arguments);
        l_usages.append(l_variant.usage);
        // The command's own variants belong to its owner.
        l_variant.owner_id = f_owner_id;
    }
    if (l_spec.usage.isEmpty()) {
        l_usages.removeAll(QString());
        l_spec.usage = l_usages.join(QLatin1Char('\n'));
    }
    m_entries.insert(l_key, std::move(l_entry));
    for (const QString &l_alias : f_spec.aliases) {
        m_aliases.insert(l_alias.toLower(), l_key);
    }
    return true;
}

bool CommandRegistry::registerCommand(const CommandSpec &f_spec, const QString &f_owner_id)
{
    if (f_spec.variants.isEmpty()) {
        return false;
    }
    return registerCommand(f_spec, CommandHandler(), f_owner_id);
}

bool CommandRegistry::registerVariant(const QString &f_command_name, const CommandVariant &f_variant,
                                      const QString &f_owner_id)
{
    AKASHI_ASSERT_OWNER_THREAD();
    auto l_entry = m_entries.find(resolve(f_command_name));
    if (l_entry == m_entries.end() || l_entry->spec.variants.isEmpty()) {
        return false;
    }
    CommandVariant l_variant = f_variant;
    if (l_variant.id.isEmpty() || !l_variant.handler || !complete(l_entry->spec.name, l_variant)) {
        return false;
    }
    for (const CommandVariant &l_existing : l_entry->spec.variants) {
        if (l_existing.id == l_variant.id) {
            return false;
        }
        // Overlapping windows would shadow the appended form partially.
        const bool l_below = l_variant.max_args >= 0 && l_variant.max_args < l_existing.min_args;
        const bool l_above = l_existing.max_args >= 0 && l_existing.max_args < l_variant.min_args;
        if (!l_below && !l_above) {
            return false;
        }
    }

    hideSecrets(l_entry->spec, l_variant.arguments);
    l_variant.owner_id = f_owner_id;
    l_entry->spec.variants.append(std::move(l_variant));
    return true;
}

void CommandRegistry::groupNewCommands(const CommandGroup &f_group)
{
    AKASHI_ASSERT_OWNER_THREAD();
    const auto l_known = std::ranges::find(std::as_const(m_groups), f_group.title, &CommandGroup::title);
    const int l_group = int(std::distance(m_groups.cbegin(), l_known));
    if (l_known == m_groups.cend()) {
        m_groups.append(f_group);
    }
    for (Entry &l_entry : m_entries) {
        if (l_entry.group < 0) {
            l_entry.group = l_group;
        }
    }
}

void CommandRegistry::unregisterAll(const QString &f_owner_id)
{
    AKASHI_ASSERT_OWNER_THREAD();
    m_entries.removeIf([this, &f_owner_id](std::pair<const QString &, Entry &> f_item) {
        Entry &l_entry = f_item.second;
        if (l_entry.owner_id == f_owner_id) {
            for (const QString &l_alias : l_entry.spec.aliases) {
                m_aliases.remove(l_alias.toLower());
            }
            return true;
        }
        // A surviving command may still carry the owner's added variants.
        removeOwnedBy(l_entry.spec.variants, f_owner_id);
        return false;
    });
    removeOwnedBy(m_argument_types, f_owner_id);
    removeOwnedBy(m_argument_lists, f_owner_id);
}

QString CommandRegistry::resolve(const QString &f_name) const
{
    const QString l_key = f_name.toLower();
    if (m_entries.contains(l_key)) {
        return l_key;
    }
    return m_aliases.value(l_key);
}

std::optional<CommandSpec> CommandRegistry::spec(const QString &f_command_name) const
{
    AKASHI_ASSERT_OWNER_THREAD();
    const QString l_key = resolve(f_command_name);
    if (auto it = m_entries.constFind(l_key); it != m_entries.constEnd()) {
        return it->spec;
    }
    return std::nullopt;
}

CommandHandler CommandRegistry::handler(const QString &f_command_name) const
{
    AKASHI_ASSERT_OWNER_THREAD();
    const QString l_key = resolve(f_command_name);
    if (auto it = m_entries.constFind(l_key); it != m_entries.constEnd()) {
        return it->handler;
    }
    return {};
}

QStringList CommandRegistry::namesByGroup() const
{
    QStringList l_names = commandNames();
    std::ranges::sort(l_names, {}, [this](const QString &f_name) {
        const int l_group = m_entries.value(resolve(f_name)).group;
        return std::pair(l_group < 0 ? m_groups.size() : l_group, f_name);
    });
    return l_names;
}

QStringList CommandRegistry::commandNames() const
{
    AKASHI_ASSERT_OWNER_THREAD();
    return m_entries.keys();
}

bool CommandRegistry::contains(const QString &f_command_name) const
{
    AKASHI_ASSERT_OWNER_THREAD();
    return !resolve(f_command_name).isEmpty();
}

bool CommandRegistry::canUse(const QString &f_command, const std::function<bool(const QString &)> &f_can_perform) const
{
    AKASHI_ASSERT_OWNER_THREAD();
    const auto l_spec = spec(f_command);
    if (!l_spec) {
        return false;
    }
    if (l_spec->variants.isEmpty()) {
        return l_spec->permissions.passes(f_can_perform);
    }
    for (const CommandVariant &l_variant : l_spec->variants) {
        if (l_variant.permissions.passes(f_can_perform)) {
            return true;
        }
    }
    return false;
}

// Reads one extension permission string: "gamemaster+kick
// ban" is (gamemaster AND kick) OR ban. Answers false - the override
// must be skipped whole - when the validator knows a name is a typo; a
// half-applied requirement could be softer than intended.
static bool parseExtensionPermissions(const QString &f_text, const std::function<bool(const QString &)> &f_known,
                                      RequiredPermissions &f_required)
{
    f_required.groups.clear();
    const QStringList l_terms = f_text.split(QChar(' '), Qt::SkipEmptyParts);
    for (const QString &l_term : l_terms) {
        const QStringList l_members = l_term.split(QChar('+'), Qt::SkipEmptyParts);
        for (const QString &l_member : l_members) {
            if (f_known && !f_known(l_member)) {
                qCWarning(commandsLibrary) << "command_extensions: unknown permission" << l_member << "- the override was skipped";
                return false;
            }
        }
        if (!l_members.isEmpty()) {
            f_required.groups.append(l_members);
        }
    }
    return true;
}

void CommandRegistry::applyExtensions(const QString &f_path, const std::function<bool(const QString &)> &f_known_permission)
{
    AKASHI_ASSERT_OWNER_THREAD();
    const std::optional<QJsonObject> l_root = readJsonObject(f_path, QStringLiteral("command extensions"));
    if (!l_root) {
        return;
    }
    for (auto it = l_root->begin(); it != l_root->end(); ++it) {
        QString l_name = it.key().toLower();

        // "command.variant" addresses one form of a variant command.
        QString l_variant_id;
        if (const int l_dot = l_name.indexOf(QChar('.')); l_dot >= 0) {
            l_variant_id = l_name.mid(l_dot + 1);
            l_name = l_name.left(l_dot);
        }

        auto l_entry = m_entries.find(l_name);
        if (l_entry == m_entries.end()) {
            qCWarning(commandsLibrary) << "command_extensions: unknown command" << l_name;
            continue;
        }

        const QJsonObject l_ext = it.value().toObject();

        if (!l_variant_id.isEmpty()) {
            bool l_found = false;
            for (CommandVariant &l_variant : l_entry->spec.variants) {
                if (l_variant.id == l_variant_id) {
                    if (l_ext.contains(QStringLiteral("permissions"))) {
                        RequiredPermissions l_required;
                        if (parseExtensionPermissions(l_ext.value(QStringLiteral("permissions")).toString(), f_known_permission, l_required)) {
                            l_variant.permissions = l_required;
                        }
                    }
                    l_found = true;
                    break;
                }
            }
            if (!l_found) {
                qCWarning(commandsLibrary) << "command_extensions:" << l_name << "has no variant" << l_variant_id;
            }
            continue;
        }

        if (l_ext.contains(QStringLiteral("aliases"))) {
            const QStringList l_new_aliases = l_ext.value(QStringLiteral("aliases")).toString().split(QChar(' '), Qt::SkipEmptyParts);
            for (const QString &l_alias : l_new_aliases) {
                const QString l_alias_key = l_alias.toLower();
                if (resolve(l_alias_key) == l_name) {
                    continue;
                }
                if (m_entries.contains(l_alias_key) || m_aliases.contains(l_alias_key)) {
                    qCWarning(commandsLibrary) << "command_extensions:" << l_name << "alias" << l_alias << "collides with an existing command or alias";
                    continue;
                }
                l_entry->spec.aliases.append(l_alias_key);
                m_aliases.insert(l_alias_key, l_name);
            }
        }

        if (l_ext.contains(QStringLiteral("permissions"))) {
            if (!l_entry->spec.variants.isEmpty()) {
                qCWarning(commandsLibrary) << "command_extensions:" << l_name << "has forms with their own permissions; address one as"
                                           << l_name + QStringLiteral(".<variant>") << "instead";
            }
            else {
                RequiredPermissions l_required;
                if (parseExtensionPermissions(l_ext.value(QStringLiteral("permissions")).toString(), f_known_permission, l_required)) {
                    l_entry->spec.permissions = l_required;
                }
            }
        }
    }
}

} // namespace akashi
