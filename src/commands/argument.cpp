#include "akashi/argument.h"

namespace akashi {

Argument Argument::choice(const QString &f_name, const QStringList &f_choices)
{
    Argument l_argument{f_name, Kind::Choice};
    l_argument.choices = f_choices;
    return l_argument;
}

Argument Argument::of(const QString &f_type, const QString &f_name)
{
    return {f_name, Kind::Custom, f_type};
}

Argument &Argument::between(int f_smallest, int f_largest)
{
    smallest = f_smallest;
    largest = f_largest;
    return *this;
}

Argument &Argument::orNothing()
{
    can_be_left_out = true;
    return *this;
}

Argument &Argument::defaultsTo(const QVariant &f_value)
{
    default_value = f_value;
    return orNothing();
}

Argument &Argument::toTheEnd()
{
    takes_the_rest = true;
    return *this;
}

Argument &Argument::separatedBy(const QString &f_separator)
{
    separator = f_separator;
    takes_the_rest = takes_the_rest || f_separator == QLatin1String(" ");
    return *this;
}

Argument &Argument::suggesting(const QStringList &f_values)
{
    choices = f_values;
    return *this;
}

Argument &Argument::from(const QString &f_list)
{
    list = f_list;
    return *this;
}

Argument &Argument::secret()
{
    is_secret = true;
    return *this;
}

Argument &Argument::meaning(const QString &f_description)
{
    description = f_description;
    return *this;
}

QString Argument::usage() const
{
    QString l_text = kind == Kind::Choice ? choices.join(QLatin1Char('|')) : name;
    if (!separator.isEmpty()) {
        l_text += separator + QStringLiteral("...");
    }
    return can_be_left_out ? QLatin1Char('[') + l_text + QLatin1Char(']') : QLatin1Char('<') + l_text + QLatin1Char('>');
}

} // namespace akashi
