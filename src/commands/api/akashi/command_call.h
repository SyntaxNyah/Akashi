#pragma once

#include "akashi/library_export.h"

#include <QString>
#include <QStringList>
#include <QVariant>

#include <optional>

namespace akashi {

// Somebody using a command. The program derives its own class from this, with
// whatever its commands need to know about that somebody.
class AKASHI_LIBRARY_EXPORT CommandCall
{
  public:
    CommandCall(const QString &f_command_name, const QStringList &f_arguments);
    virtual ~CommandCall();

    // Tells whoever used the command something.
    virtual void reply(const QString &f_message) = 0;
    virtual bool canPerform(const QString &f_permission) const = 0;

    // The name the command was added with, also when an alias was typed.
    QString commandName() const;

    // The arguments that the command described, by name. Asking for one that
    // was left out and has no default gives an empty value, 0 or false.
    bool has(const QString &f_name) const;
    QVariant value(const QString &f_name) const;
    QString text(const QString &f_name) const;
    int number(const QString &f_name) const;
    bool isYes(const QString &f_name) const;
    // A time span.
    qint64 seconds(const QString &f_name) const;

    // The arguments as they were typed.
    int argc() const;
    const QStringList &arguments() const;
    QString argument(int f_index) const;
    std::optional<int> argumentAsInt(int f_index) const;

  private:
    friend class CommandRegistry;

    QString m_command_name;
    QStringList m_arguments;
    QVariantHash m_values;
};

} // namespace akashi
