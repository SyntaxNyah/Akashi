#pragma once

#include "akashi/settings_export.h"

#include <QString>
#include <QVariant>

#include <functional>

namespace akashi {

// One declared setting: key, typed default, description and an optional value check.
class SETTINGS_EXPORT ConfigEntry
{
  public:
    using Check = std::function<bool(const QVariant &)>;

    ConfigEntry(const QString &f_key, const QVariant &f_default, const QString &f_description, Check f_check = {});

    QString key() const;
    QVariant defaultValue() const;
    // The type of a setting is the type of its default value.
    int typeId() const;
    QString description() const;
    bool checkValue(const QVariant &f_value) const;

  private:
    QString m_key;
    QVariant m_default;
    QString m_description;
    Check m_check;
};

// The value must be a number between min and max.
SETTINGS_EXPORT ConfigEntry::Check inRange(double f_min, double f_max);
// The value must be a number of at least min.
SETTINGS_EXPORT ConfigEntry::Check atLeast(double f_min);
// The value must be a number of at most max.
SETTINGS_EXPORT ConfigEntry::Check atMost(double f_max);
// Every given check must pass.
SETTINGS_EXPORT ConfigEntry::Check allOf(const QList<ConfigEntry::Check> &f_checks);
// The value must be one of the given words, compared without case.
SETTINGS_EXPORT ConfigEntry::Check oneOf(const QStringList &f_words);
// The value must be empty or a time of day like 04:30.
SETTINGS_EXPORT ConfigEntry::Check emptyOrTime();
// The value must be a well-formed http or https URL.
SETTINGS_EXPORT ConfigEntry::Check url();
// An empty value passes; anything else must pass the given check.
SETTINGS_EXPORT ConfigEntry::Check emptyOr(ConfigEntry::Check f_check);

} // namespace akashi
