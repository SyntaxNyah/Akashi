#include "settings/config_store.h"

#include "settings/json_settings.h"
#include "settings/setting_notifier.h"
#include "shared/convert.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QLoggingCategory>

#include <algorithm>
#include <utility>

Q_LOGGING_CATEGORY(settingsLog, "akashi.config")

namespace akashi {

ConfigStore::ConfigStore(const QString &f_root, QObject *parent) :
    QObject(parent),
    m_root(f_root)
{
    m_formats.insert(QStringLiteral("json"),
                     {JsonSettings::format(), QStringLiteral("core")});
}

QString ConfigStore::rootPath() const
{
    return m_root;
}

QString ConfigStore::filePath(const QString &f_file_name) const
{
    return m_root + "/" + f_file_name;
}

bool ConfigStore::declare(const QString &f_name, const QList<ConfigEntry> &f_entries)
{
    m_entries.insert(f_name, f_entries);
    settings(f_name);
    return loadDeclaredValues(f_name);
}

bool ConfigStore::declarePlugin(const QString &f_plugin_id, const QList<ConfigEntry> &f_entries,
                                const QString &f_format)
{
    QDir(m_root).mkpath("plugins");
    const QString l_name = "plugins/" + f_plugin_id;
    m_file_formats.insert(l_name, f_format);
    return declare(l_name, f_entries);
}

void ConfigStore::unregisterAll(const QString &f_plugin_id)
{
    const QString l_name = "plugins/" + f_plugin_id;
    m_entries.remove(l_name);
    m_values.remove(l_name);
    m_file_formats.remove(l_name);
    // Saves what is pending; the next declarePlugin reads the file afresh.
    delete m_open_settings.take(l_name);
}

QVariant ConfigStore::value(const QString &f_name, const QString &f_key) const
{
    const QHash<QString, QVariant> l_values = m_values.value(f_name);
    if (!l_values.contains(f_key)) {
        qCWarning(settingsLog) << f_name << "has no declared setting" << f_key;
        return QVariant();
    }
    return l_values.value(f_key);
}

// The same value, described by Qt's own type information. On Windows a
// QVariant built in a plugin can point at a description inside the plugin,
// which is gone once the plugin is unloaded.
static QVariant withQtTypes(const QVariant &f_value)
{
    switch (f_value.typeId()) {
    case QMetaType::QVariantMap:
    {
        QVariantMap l_map = f_value.toMap();
        for (QVariant &l_item : l_map) {
            l_item = withQtTypes(l_item);
        }
        return l_map;
    }
    case QMetaType::QVariantList:
    {
        QVariantList l_list = f_value.toList();
        for (QVariant &l_item : l_list) {
            l_item = withQtTypes(l_item);
        }
        return l_list;
    }
    default:
        return QVariant(QMetaType(f_value.typeId()), f_value.constData());
    }
}

void ConfigStore::setValue(const QString &f_name, const QString &f_key, const QVariant &f_value)
{
    // Kept after the caller is gone: in the file's cache and below.
    const QVariant l_value = withQtTypes(f_value);
    settings(f_name)->setValue(f_key, l_value);
    if (m_values.contains(f_name)) {
        const QVariant l_old = std::exchange(m_values[f_name][f_key], l_value);
        if (l_old != l_value) {
            tellChanged(f_name, f_key, l_old, l_value);
        }
    }
}

void ConfigStore::tellChanged(const QString &f_name, const QString &f_key, const QVariant &f_old, const QVariant &f_new)
{
    Q_EMIT valueChanged(f_name, f_key, f_old, f_new);
    if (SettingNotifier *l_notifier = m_notifiers.value({f_name, f_key})) {
        Q_EMIT l_notifier->changed();
    }
}

QList<ConfigEntry> ConfigStore::entries(const QString &f_name) const { return m_entries.value(f_name); }

QStringList ConfigStore::declaredNames() const
{
    QStringList l_names = m_entries.keys();
    l_names.sort();
    return l_names;
}

// What a setting takes, in words.
static QString describeValues(const ConfigEntry &f_entry)
{
    const ConfigEntry::Check &l_check = f_entry.check();
    if (f_entry.typeId() == QMetaType::Bool) {
        return QStringLiteral("yes or no");
    }
    if (!l_check.words.isEmpty()) {
        return QStringLiteral("one of these: ") + l_check.words.join(QStringLiteral(", "));
    }
    if (f_entry.typeId() == QMetaType::QTime) {
        return QStringLiteral("a time like 04:30");
    }
    if (f_entry.options().kind == SettingKind::Url) {
        return QStringLiteral("an address that starts with http:// or https://");
    }
    const auto l_number = [](double f_number) { return QString::number(f_number, 'g', 15); };
    if (l_check.smallest && l_check.largest) {
        return QStringLiteral("a number from %1 to %2").arg(l_number(*l_check.smallest), l_number(*l_check.largest));
    }
    if (l_check.smallest) {
        return QStringLiteral("a number, %1 or more").arg(l_number(*l_check.smallest));
    }
    if (l_check.largest) {
        return QStringLiteral("a number, %1 or less").arg(l_number(*l_check.largest));
    }
    if (f_entry.typeId() == QMetaType::Int || f_entry.typeId() == QMetaType::Double) {
        return QStringLiteral("a number");
    }
    return {};
}

std::optional<QString> ConfigStore::change(const QString &f_name, const QString &f_key, const QString &f_text)
{
    const ConfigEntry *l_entry = findEntry(f_name, f_key);
    if (!l_entry) {
        return QStringLiteral("There is no setting called %1.").arg(f_key);
    }
    QString l_text = f_text;
    if (l_entry->typeId() == QMetaType::Bool) {
        const QString l_word = f_text.toLower();
        l_text = l_word == QStringLiteral("yes") || l_word == QStringLiteral("on")   ? QStringLiteral("true")
                 : l_word == QStringLiteral("no") || l_word == QStringLiteral("off") ? QStringLiteral("false")
                                                                                     : f_text;
    }
    const std::optional<QVariant> l_value = convertValue(l_text, l_entry->typeId());
    if (!l_value || !l_entry->checkValue(*l_value)) {
        const QString l_values = describeValues(*l_entry);
        return l_values.isEmpty() ? QStringLiteral("That value does not fit %1.").arg(f_key) : QStringLiteral("%1 has to be %2.").arg(f_key, l_values);
    }
    setValue(f_name, f_key, *l_value);
    QSettings *l_file = settings(f_name);
    l_file->sync();
    if (l_file->status() != QSettings::NoError) {
        return QStringLiteral("%1 is changed until the server restarts, but the file could not be written.").arg(f_key);
    }
    return std::nullopt;
}

void ConfigStore::registerFormat(const QString &f_name, QSettings::Format f_format,
                                 const QString &f_owner)
{
    m_formats.insert(f_name, {f_format, f_owner});
}

void ConfigStore::unregisterFormat(const QString &f_name)
{
    m_formats.remove(f_name);
}

bool ConfigStore::ownsFormat(const QString &f_owner) const
{
    return std::any_of(m_formats.cbegin(), m_formats.cend(), [&f_owner](const FormatEntry &f_entry) {
        return f_entry.owner_id == f_owner;
    });
}

void ConfigStore::registerFileFormat(const QString &f_name, const QString &f_format)
{
    m_file_formats.insert(f_name, f_format);
}

QSettings *ConfigStore::settings(const QString &f_name)
{
    QSettings *l_settings = m_open_settings.value(f_name);
    if (l_settings) {
        return l_settings;
    }

    QString l_ext = formatExtension(f_name);
    auto l_it = m_formats.constFind(l_ext);
    if (l_it == m_formats.constEnd()) {
        qCCritical(settingsLog) << "ConfigStore: unknown format" << l_ext
                                << "for" << f_name << "- falling back to JSON";
        l_ext = QStringLiteral("json");
        l_it = m_formats.constFind(l_ext);
    }

    migrateConfigFile(f_name, l_ext);
    l_settings = new QSettings(filePath(f_name + "." + l_ext),
                               l_it->format, this);
    m_open_settings.insert(f_name, l_settings);
    return l_settings;
}

QString ConfigStore::formatExtension(const QString &f_name) const
{
    return m_file_formats.value(f_name, QStringLiteral("json"));
}

QString ConfigStore::documentation(const QString &f_name) const
{
    QString l_text = "# " + f_name + ".json\n\n| Setting | Default | Description |\n|---|---|---|\n";
    const QList<ConfigEntry> l_entries = m_entries.value(f_name);
    for (const ConfigEntry &l_entry : l_entries) {
        l_text += "| " + l_entry.key() + " | " + l_entry.defaultValue().toString() + " | " + l_entry.description() + " |\n";
    }
    return l_text;
}

void ConfigStore::reload()
{
    for (QSettings *l_settings : std::as_const(m_open_settings)) {
        l_settings->sync();
    }

    for (auto l_iterator = m_entries.keyBegin(); l_iterator != m_entries.keyEnd(); ++l_iterator) {
        const QString l_name = *l_iterator;
        const QHash<QString, QVariant> l_old_values = m_values.value(l_name);
        // A broken value on reload keeps the old values instead of stopping the server.
        if (!loadDeclaredValues(l_name)) {
            m_values.insert(l_name, l_old_values);
            continue;
        }
        const QHash<QString, QVariant> l_new_values = m_values.value(l_name);
        for (auto l_value_iterator = l_new_values.begin(); l_value_iterator != l_new_values.end(); ++l_value_iterator) {
            if (l_old_values.value(l_value_iterator.key()) != l_value_iterator.value()) {
                tellChanged(l_name, l_value_iterator.key(), l_old_values.value(l_value_iterator.key()), l_value_iterator.value());
            }
        }
    }

    Q_EMIT configReloaded();
}

SettingNotifier *ConfigStore::notifier(const QString &f_name, const QString &f_key)
{
    const auto l_pair = std::make_pair(f_name, f_key);
    SettingNotifier *l_notifier = m_notifiers.value(l_pair);
    if (!l_notifier) {
        l_notifier = new SettingNotifier(this);
        m_notifiers.insert(l_pair, l_notifier);
    }
    return l_notifier;
}

QString ConfigStore::resolveRootPath()
{
    const QStringList l_arguments = QCoreApplication::arguments();
    const int l_index = l_arguments.indexOf("--config-root");
    if (l_index != -1 && l_index + 1 < l_arguments.size()) {
        return l_arguments.at(l_index + 1);
    }

    const QString l_env = qEnvironmentVariable("AKASHI_CONFIG_ROOT");
    if (!l_env.isEmpty()) {
        return l_env;
    }

    return QStringLiteral("config");
}

void ConfigStore::migrateConfigFile(const QString &f_name, const QString &f_extension, const QString &f_new_name)
{
    const QString l_target_name = f_new_name.isEmpty() ? f_name : f_new_name;
    const QString l_target_path = filePath(l_target_name + "." + f_extension);
    if (QFileInfo::exists(l_target_path)) {
        return;
    }

    auto l_it = m_formats.constFind(f_extension);
    if (l_it == m_formats.constEnd()) {
        return;
    }

    // The newest home of the old name is the source: a name migration
    // prefers the already-converted file over the INI it once came from,
    // so edits made since the conversion travel along.
    QString l_source_path = filePath(f_name + ".ini");
    QSettings::Format l_source_format = QSettings::IniFormat;
    if (!f_new_name.isEmpty() && QFileInfo::exists(filePath(f_name + "." + f_extension))) {
        l_source_path = filePath(f_name + "." + f_extension);
        l_source_format = l_it->format;
    }
    if (!QFileInfo::exists(l_source_path)) {
        return;
    }

    QSettings l_source(l_source_path, l_source_format);
    QSettings l_target(l_target_path, l_it->format);
    const QStringList l_keys = l_source.allKeys();
    for (const QString &l_key : l_keys) {
        QVariant l_value = l_source.value(l_key);
        const ConfigEntry *l_entry = findEntry(f_name, l_key);
        if (l_entry) {
            l_value = convertValue(l_value, l_entry->typeId()).value_or(l_value);
        }
        l_target.setValue(l_key, l_value);
    }
    l_target.sync();
    qCInfo(settingsLog) << "Converted" << l_source_path << "to" << l_target_path;
}

bool ConfigStore::loadDeclaredValues(const QString &f_name)
{
    QSettings *l_settings = settings(f_name);
    const QList<ConfigEntry> l_entries = m_entries.value(f_name);

    const QString l_ext = formatExtension(f_name);
    const QString l_file_label = filePath(f_name + "." + l_ext);

    // Unknown keys are reported so typos do not go unnoticed.
    const QStringList l_file_keys = l_settings->allKeys();
    for (const QString &l_key : l_file_keys) {
        if (!findEntry(f_name, l_key)) {
            qCWarning(settingsLog) << l_file_label << "has an unknown setting" << l_key;
        }
    }

    QHash<QString, QVariant> l_values;
    bool l_valid = true;
    for (const ConfigEntry &l_entry : l_entries) {
        const QVariant l_raw = l_settings->value(l_entry.key());
        if (!l_raw.isValid()) {
            l_values.insert(l_entry.key(), l_entry.defaultValue());
            continue;
        }

        const std::optional<QVariant> l_value = convertValue(l_raw, l_entry.typeId());
        if (!l_value) {
            qCCritical(settingsLog) << l_file_label << l_entry.key() << "must be of type" << QMetaType(l_entry.typeId()).name() << "- got" << l_raw.toString();
            l_valid = false;
            continue;
        }
        if (!l_entry.checkValue(*l_value)) {
            qCCritical(settingsLog) << l_file_label << l_entry.key() << "has an invalid value" << l_raw.toString();
            l_valid = false;
            continue;
        }
        l_values.insert(l_entry.key(), *l_value);
    }

    m_values.insert(f_name, l_values);
    return l_valid;
}

const ConfigEntry *ConfigStore::findEntry(const QString &f_name, const QString &f_key) const
{
    const auto l_iterator = m_entries.constFind(f_name);
    if (l_iterator == m_entries.constEnd()) {
        return nullptr;
    }
    for (const ConfigEntry &l_entry : l_iterator.value()) {
        if (l_entry.key() == f_key) {
            return &l_entry;
        }
    }
    return nullptr;
}

} // namespace akashi
