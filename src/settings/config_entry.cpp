#include "akashi/config_entry.h"

#include <QTime>
#include <QUrl>

#include <algorithm>

namespace akashi {

ConfigEntry::ConfigEntry(const QString &f_key, const QVariant &f_default, const QString &f_description, const Check &f_check, const SettingOptions &f_options) :
    m_key(f_key),
    m_default(f_default),
    m_description(f_description),
    m_check(f_check),
    m_options(f_options)
{}

QString ConfigEntry::key() const
{
    return m_key;
}

QVariant ConfigEntry::defaultValue() const
{
    return m_default;
}

int ConfigEntry::typeId() const
{
    return m_default.typeId();
}

QString ConfigEntry::description() const
{
    return m_description;
}

bool ConfigEntry::checkValue(const QVariant &f_value) const
{
    return m_check(f_value);
}

const ConfigEntry::Check &ConfigEntry::check() const
{
    return m_check;
}

const SettingOptions &ConfigEntry::options() const
{
    return m_options;
}

ConfigEntry::Check inRange(double f_min, double f_max) { return allOf({atLeast(f_min), atMost(f_max)}); }

ConfigEntry::Check atLeast(double f_min)
{
    return {.fits = [f_min](const QVariant &f_value) { return f_value.toDouble() >= f_min; }, .smallest = f_min};
}

ConfigEntry::Check atMost(double f_max)
{
    return {.fits = [f_max](const QVariant &f_value) { return f_value.toDouble() <= f_max; }, .largest = f_max};
}

ConfigEntry::Check allOf(const QList<ConfigEntry::Check> &f_checks)
{
    ConfigEntry::Check l_all;
    for (const ConfigEntry::Check &l_check : f_checks) {
        if (l_check.smallest) {
            l_all.smallest = std::max(l_all.smallest.value_or(*l_check.smallest), *l_check.smallest);
        }
        if (l_check.largest) {
            l_all.largest = std::min(l_all.largest.value_or(*l_check.largest), *l_check.largest);
        }
        l_all.words += l_check.words;
    }
    l_all.fits = [f_checks](const QVariant &f_value) {
        return std::all_of(f_checks.cbegin(), f_checks.cend(), [&f_value](const ConfigEntry::Check &f_check) { return f_check(f_value); });
    };
    return l_all;
}

ConfigEntry::Check oneOf(const QStringList &f_words)
{
    return {.fits = [f_words](const QVariant &f_value) { return f_words.contains(f_value.toString(), Qt::CaseInsensitive); }, .words = f_words};
}

ConfigEntry::Check emptyOrTime()
{
    return {.fits = [](const QVariant &f_value) { return f_value.toString().isEmpty() || f_value.toTime().isValid(); }};
}

ConfigEntry::Check url()
{
    return {.fits = [](const QVariant &f_value) {
        const QUrl l_url(f_value.toString(), QUrl::StrictMode);
        return l_url.isValid() && !l_url.host().isEmpty() &&
               (l_url.scheme() == QStringLiteral("http") || l_url.scheme() == QStringLiteral("https"));
    }};
}

ConfigEntry::Check emptyOr(const ConfigEntry::Check &f_check)
{
    ConfigEntry::Check l_check = f_check;
    l_check.fits = [f_check](const QVariant &f_value) { return f_value.toString().isEmpty() || f_check(f_value); };
    return l_check;
}

} // namespace akashi
