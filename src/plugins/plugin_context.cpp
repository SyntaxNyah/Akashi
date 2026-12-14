#include "akashi/plugin_context.h"

#include "commands/command_registry.h"
#include "log/log.h"
#include "plugins/service_registry.h"
#include "settings/config_store.h"
#include "shared/convert.h"
#include "shared/files.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLoggingCategory>

#include <utility>

Q_DECLARE_LOGGING_CATEGORY(pluginsLibrary)

namespace akashi {

PluginContext::PluginContext(ServiceRegistry *f_services, const PluginInfo &f_info, const QString &f_data_dir) :
    m_services(f_services),
    m_info(f_info),
    m_data_dir(f_data_dir),
    m_about(f_info.about)
{}

PluginContext::~PluginContext() = default;

QString PluginContext::pluginId() const { return m_info.id; }
ServiceVersion PluginContext::pluginVersion() const { return m_info.version; }
ServiceRegistry *PluginContext::serviceRegistry() const { return m_services; }

void PluginContext::setAbout(const QString &f_text) { m_about = f_text; }
QString PluginContext::about() const { return m_about; }

QStringList PluginContext::features()
{
    return {QStringLiteral("commands"), QStringLiteral("log")};
}

// Everything a plugin reads or writes stays in here.
QString PluginContext::pluginFolder() const
{
    return QFileInfo(m_data_dir + QLatin1Char('/') + m_info.id).absoluteFilePath();
}

bool PluginContext::uses(const QString &f_feature) const
{
    return m_info.uses.contains(f_feature);
}

bool PluginContext::allows(const QString &f_feature, const QString &f_action) const
{
    if (uses(f_feature)) {
        return true;
    }
    qCWarning(pluginsLibrary).noquote() << QStringLiteral("Refused plugin %1 to %2: add \"%3\" to its \"uses\" list if that is intended").arg(m_info.id, f_action, f_feature);
    return false;
}

QString PluginContext::settingsFile() const
{
    return QStringLiteral("plugins/") + m_info.id;
}

bool PluginContext::declareSettings(const QList<ConfigEntry> &f_entries, const QString &f_format)
{
    const auto l_config = m_services->resolve<ConfigStore>(QStringLiteral("akashi.config"));
    if (!l_config) {
        return false;
    }
    for (const ConfigEntry &l_entry : f_entries) {
        m_settings.removeIf([&l_entry](const ConfigEntry &f_known) { return f_known.key() == l_entry.key(); });
        m_settings.append(l_entry);
    }
    return l_config->declarePlugin(m_info.id, m_settings, f_format);
}

QVariant PluginContext::setting(const QString &f_key) const
{
    const auto l_config = m_services->resolve<ConfigStore>(QStringLiteral("akashi.config"));
    if (!l_config) {
        return {};
    }
    for (const ConfigEntry &l_entry : m_settings) {
        if (l_entry.key() == f_key) {
            return l_config->value(settingsFile(), f_key);
        }
    }
    return l_config->settings(settingsFile())->value(f_key);
}

bool PluginContext::setSetting(const QString &f_key, const QVariant &f_value)
{
    const auto l_config = m_services->resolve<ConfigStore>(QStringLiteral("akashi.config"));
    if (!l_config) {
        return false;
    }
    QVariant l_value = f_value;
    for (const ConfigEntry &l_entry : std::as_const(m_settings)) {
        if (l_entry.key() != f_key || l_value.typeId() == l_entry.typeId()) {
            continue;
        }
        const std::optional<QVariant> l_converted = convertValue(f_value, l_entry.typeId());
        if (!l_converted) {
            qCWarning(pluginsLibrary) << "Plugin" << m_info.id << "wrote" << f_value << "to its setting" << f_key << "which holds another type; kept the old value";
            return false;
        }
        l_value = *l_converted;
    }
    l_config->setValue(settingsFile(), f_key, l_value);
    l_config->settings(settingsFile())->sync();
    return true;
}

QString PluginContext::dataFolder()
{
    const QString l_folder = pluginFolder();
    QDir().mkpath(l_folder);
    return l_folder;
}

QByteArray PluginContext::readFile(const QString &f_path) const
{
    const std::optional<QString> l_path = pathInside(pluginFolder(), f_path);
    if (!l_path) {
        return {};
    }
    QFile l_file(*l_path);
    return l_file.open(QIODevice::ReadOnly) ? l_file.readAll() : QByteArray();
}

bool PluginContext::writeFile(const QString &f_path, const QByteArray &f_data)
{
    const std::optional<QString> l_path = pathInside(pluginFolder(), f_path);
    return l_path && !akashi::writeFile(*l_path, f_data);
}

bool PluginContext::fileExists(const QString &f_path) const
{
    const std::optional<QString> l_path = pathInside(pluginFolder(), f_path);
    return l_path && QFileInfo::exists(*l_path);
}

bool PluginContext::offerService(std::shared_ptr<Service> f_service)
{
    if (!f_service) {
        return false;
    }
    if (!m_info.offers.contains(f_service->serviceId())) {
        qCWarning(pluginsLibrary) << "Refused plugin" << m_info.id << "to share the service" << f_service->serviceId() << "- add it to its \"offers\" list";
        return false;
    }
    return m_services->registerService(std::move(f_service), m_info.id);
}

std::shared_ptr<Service> PluginContext::findService(const QString &f_service_id) const
{
    if (!m_info.needs.contains(f_service_id)) {
        qCWarning(pluginsLibrary) << "Refused plugin" << m_info.id << "the service" << f_service_id << "- add it to its \"needs\" list";
        return nullptr;
    }
    return m_services->resolve<Service>(f_service_id);
}

// A plugin's commands are a group of their own: "Modbot" for akashi.modbot.
static void groupCommands(CommandRegistry &f_commands, const PluginInfo &f_info)
{
    QString l_title = f_info.id.section(QLatin1Char('.'), -1).replace(QLatin1Char('-'), QLatin1Char(' '));
    l_title.replace(0, 1, l_title.first(1).toUpper());
    f_commands.groupNewCommands({.title = l_title, .icon = QStringLiteral("grid"), .section = QStringLiteral("Plugins")});
}

bool PluginContext::addCommand(const CommandSpec &f_spec, CommandHandler f_handler)
{
    if (!allows(QStringLiteral("commands"), QStringLiteral("add the command /") + f_spec.name)) {
        return false;
    }
    const auto l_commands = m_services->resolve<CommandRegistry>(QStringLiteral("akashi.commands"));
    if (!l_commands || !l_commands->registerCommand(f_spec, std::move(f_handler), m_info.id)) {
        return false;
    }
    groupCommands(*l_commands, m_info);
    return true;
}

bool PluginContext::addCommand(const CommandSpec &f_spec)
{
    if (!allows(QStringLiteral("commands"), QStringLiteral("add the command /") + f_spec.name)) {
        return false;
    }
    const auto l_commands = m_services->resolve<CommandRegistry>(QStringLiteral("akashi.commands"));
    if (!l_commands || !l_commands->registerCommand(f_spec, m_info.id)) {
        return false;
    }
    groupCommands(*l_commands, m_info);
    return true;
}

bool PluginContext::addCommandVariant(const QString &f_command, const CommandVariant &f_variant)
{
    if (!allows(QStringLiteral("commands"), QStringLiteral("extend the command /") + f_command)) {
        return false;
    }
    const auto l_commands = m_services->resolve<CommandRegistry>(QStringLiteral("akashi.commands"));
    return l_commands && l_commands->registerVariant(f_command, f_variant, m_info.id);
}

bool PluginContext::log(const LogEntry &f_entry)
{
    if (!allows(QStringLiteral("log"), QStringLiteral("write to the log"))) {
        return false;
    }
    const auto l_log = m_services->resolve<Log>(QStringLiteral("akashi.log"));
    if (!l_log) {
        return false;
    }
    l_log->add(f_entry);
    return true;
}

bool PluginContext::addLogTemplate(const QString &f_type, const QString &f_template)
{
    if (!allows(QStringLiteral("log"), QStringLiteral("add the log template ") + f_type)) {
        return false;
    }
    const auto l_log = m_services->resolve<Log>(QStringLiteral("akashi.log"));
    if (!l_log || l_log->hasTemplate(f_type)) {
        return false;
    }
    l_log->setTemplate(f_type, f_template, m_info.id);
    return true;
}

QStringList PluginContext::recentLog(const QString &f_group, int f_count) const
{
    if (!allows(QStringLiteral("log"), QStringLiteral("read the log"))) {
        return {};
    }
    QStringList l_lines;
    if (const auto l_log = m_services->resolve<Log>(QStringLiteral("akashi.log"))) {
        const QList<LogEntry> l_events = l_log->recent(f_group, f_count);
        for (const LogEntry &l_event : l_events) {
            l_lines.append(l_log->format(l_event));
        }
    }
    return l_lines;
}

} // namespace akashi
