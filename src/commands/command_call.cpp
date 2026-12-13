#include "akashi/command_call.h"

namespace akashi {

CommandCall::CommandCall(const QString &f_command_name, const QStringList &f_arguments) :
    m_command_name(f_command_name),
    m_arguments(f_arguments)
{}

CommandCall::~CommandCall() = default;

QString CommandCall::commandName() const { return m_command_name; }

bool CommandCall::has(const QString &f_name) const { return m_values.contains(f_name); }
QVariant CommandCall::value(const QString &f_name) const { return m_values.value(f_name); }
QString CommandCall::text(const QString &f_name) const { return value(f_name).toString(); }
int CommandCall::number(const QString &f_name) const { return value(f_name).toInt(); }
bool CommandCall::isYes(const QString &f_name) const { return value(f_name).toBool(); }
qint64 CommandCall::seconds(const QString &f_name) const { return value(f_name).toLongLong(); }

int CommandCall::argc() const { return m_arguments.size(); }
const QStringList &CommandCall::arguments() const { return m_arguments; }
QString CommandCall::argument(int f_index) const { return m_arguments.value(f_index); }

std::optional<int> CommandCall::argumentAsInt(int f_index) const
{
    bool l_is_number = false;
    const int l_number = argument(f_index).toInt(&l_is_number);
    return l_is_number ? std::optional(l_number) : std::nullopt;
}

} // namespace akashi
