#pragma once

#include "akashi/library_export.h"

#include <QString>
#include <QVariant>

#include <functional>
#include <optional>

namespace akashi {

// What a client shows to edit a setting.
enum class SettingKind
{
    // Follows from the default value: yes or no, a whole or a decimal number, a
    // time, a table for a list, or else text. With oneOf() it is a choice.
    FromValue,
    LongText, // text that can have several lines
    Url,
    Color, // the number of the color, as Discord wants it
    List,  // texts with commas between them
};

// Who may change a setting while the server runs, for example with /config.
struct SettingOptions
{
    // The permission it takes, like permission::settings_server. Without one
    // only somebody with "super" may change it.
    QString permission = {};
    // Nobody is shown the value, only whether there is one.
    bool is_secret = false;
    // Can only be changed in the file itself.
    bool only_in_file = false;
    // A new value is used after a restart.
    bool needs_restart = false;
    // What a form calls it. Without one that is made from its key.
    QString title = {};
    // The heading it stands under in a form, like "Logging". Settings of one
    // group do not have to be declared next to each other.
    QString group = {};
    // The picture beside that heading, see the README of the plugins. One setting
    // of a group is enough.
    QString icon = {};
    SettingKind kind = SettingKind::FromValue;
};

// What a value has to be like. The limits and words are there to be shown.
struct SettingCheck
{
    std::function<bool(const QVariant &)> fits = {};
    std::optional<double> smallest = {};
    std::optional<double> largest = {};
    QStringList words = {};

    bool operator()(const QVariant &f_value) const { return !fits || fits(f_value); }
};

// One declared setting: key, typed default, description and an optional value check.
class AKASHI_LIBRARY_EXPORT ConfigEntry
{
  public:
    using Check = SettingCheck;

    ConfigEntry(const QString &f_key, const QVariant &f_default, const QString &f_description, const Check &f_check = {}, const SettingOptions &f_options = {});

    QString key() const;
    QVariant defaultValue() const;
    // The type of a setting is the type of its default value.
    int typeId() const;
    QString description() const;
    bool checkValue(const QVariant &f_value) const;
    const Check &check() const;
    const SettingOptions &options() const;

  private:
    QString m_key;
    QVariant m_default;
    QString m_description;
    Check m_check;
    SettingOptions m_options;
};

// The value must be a number between min and max.
AKASHI_LIBRARY_EXPORT ConfigEntry::Check inRange(double f_min, double f_max);
// The value must be a number of at least min.
AKASHI_LIBRARY_EXPORT ConfigEntry::Check atLeast(double f_min);
// The value must be a number of at most max.
AKASHI_LIBRARY_EXPORT ConfigEntry::Check atMost(double f_max);
// Every given check must pass.
AKASHI_LIBRARY_EXPORT ConfigEntry::Check allOf(const QList<ConfigEntry::Check> &f_checks);
// The value must be one of the given words, compared without case.
AKASHI_LIBRARY_EXPORT ConfigEntry::Check oneOf(const QStringList &f_words);
// The value must be empty or a time of day like 04:30.
AKASHI_LIBRARY_EXPORT ConfigEntry::Check emptyOrTime();
// The value must be a well-formed http or https URL.
AKASHI_LIBRARY_EXPORT ConfigEntry::Check url();
// An empty value passes; anything else must pass the given check.
AKASHI_LIBRARY_EXPORT ConfigEntry::Check emptyOr(const ConfigEntry::Check &f_check);

} // namespace akashi
