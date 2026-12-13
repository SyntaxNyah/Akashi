#pragma once

// Server internals: this can change with any server build. A plugin that
// includes it lists "internals" in its plugin.json and is rebuilt with every
// server.

#include "akashi/log_event.h"
#include "akashi/service.h"
#include "akashi_core_export.h"
#include "log/log.h"
#include "plugins/plugin_consumer.h"

#include <QHash>
#include <QString>
#include <QStringList>

namespace akashi {

class ConfigStore;
class LogWriterPlugin;
class ServerPluginContext;

// The server's log: the templates from text/logtext, and the writers that
// plugins bring.
class AKASHI_CORE_EXPORT LogService : public Log, public Service, public PluginConsumer
{
    Q_OBJECT

  public:
    explicit LogService(ConfigStore *f_config_store, int f_remembered = 500, QObject *parent = nullptr);

    QString serviceId() const override;
    ServiceVersion serviceVersion() const override;

    void log(const LogEvent &f_event) { add(f_event); }

    // Adds a template the way an operator may write it: with numbers like %1
    // from old config files, and with a warning about names the log does not
    // know.
    void setTemplate(const QString &f_type, const QString &f_template, const QString &f_owner_id = {}) override;

    // The server's logging setting. Writers from plugins exist only while it
    // names their mode, so this creates and drops them.
    void setLoggingMode(const QString &f_mode);

    QString pluginInterface() const override;
    bool addPlugin(QObject *f_plugin, PluginContext &f_context) override;
    QStringList removePlugin(const QString &f_plugin_id) override;

  public Q_SLOTS:
    void reloadTemplates();

  private:
    struct WriterPlugin
    {
        LogWriterPlugin *plugin = nullptr;
        ServerPluginContext *context = nullptr;
        bool has_writer = false;
    };

    bool applyLoggingMode(WriterPlugin &f_entry);

    ConfigStore *m_config_store;
    QString m_logging_mode;
    QHash<QString, WriterPlugin> m_writer_plugins;
};

} // namespace akashi
