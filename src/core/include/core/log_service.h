#pragma once

// Server internals: this can change with any server build. A plugin that
// includes it lists "internals" in its plugin.json and is rebuilt with every
// server.

#include "akashi/log_event.h"
#include "akashi/log_writer.h"
#include "akashi/service.h"
#include "akashi_core_export.h"
#include "core/plugin_consumer.h"
#include "shared/owned_registry.h"

#include <QHash>
#include <QList>
#include <QMutex>
#include <QObject>
#include <QQueue>
#include <QWaitCondition>

#include <atomic>
#include <memory>

class QThread;

namespace akashi {

class ConfigStore;
class LogWriterPlugin;

class AKASHI_CORE_EXPORT LogService : public QObject, public Service, public OwnedRegistry, public PluginConsumer
{
    Q_OBJECT

  public:
    explicit LogService(ConfigStore *f_config_store, int f_buffer_limit = 500, QObject *parent = nullptr);
    ~LogService() override;

    QString serviceId() const override;
    ServiceVersion serviceVersion() const override;

    void log(LogEvent f_event);

    QList<LogEvent> recentEvents(const QString &f_area, int f_count) const;

    // Renders an event through its type's template. Callable from any
    // thread - writers render on the worker.
    QString formatEvent(const LogEvent &f_event) const;

    // A writerId registers once; a second registration is refused with a
    // warning and the first owner keeps the writer.
    bool registerWriter(std::shared_ptr<LogWriter> f_writer, const QString &f_owner_id = {});

    // Drops the owner's writers and templates. Returns once the writers are
    // gone: the worker thread destroys them, and a plugin's writer has to be
    // finished before its code leaves.
    void unregisterAll(const QString &f_owner_id) override;

    bool hasTemplate(const QString &f_type) const;
    void registerTemplate(const QString &f_type, const QString &f_tmpl, const QString &f_owner_id = {});

    // The server's logging setting. Writers from plugins exist only while it
    // names their mode, so this creates and drops them.
    void setLoggingMode(const QString &f_mode);

    QString pluginInterface() const override;
    bool addPlugin(QObject *f_plugin, PluginContext &f_context) override;
    QStringList removePlugin(const QString &f_plugin_id) override;

  public Q_SLOTS:
    void reloadTemplates();
    void runWriterMaintenance();

  private:
    struct WriterPlugin
    {
        LogWriterPlugin *plugin = nullptr;
        PluginContext *context = nullptr;
        bool has_writer = false;
    };

    bool applyLoggingMode(WriterPlugin &f_entry);
    void dropWritersOf(const QString &f_owner_id);
    void stopWorker();
    void workerLoop();

    QString applyTemplate(const QString &f_tmpl, const LogEvent &f_event) const;
    void loadTemplates();
    static QString migratePositionalTemplate(const QString &f_key, const QString &f_tmpl);
    static void warnUnknownPlaceholders(const QString &f_key, const QString &f_tmpl);

    ConfigStore *m_config_store;
    int m_buffer_limit;

    QHash<QString, QList<LogEvent>> m_buffers;
    QHash<QString, QString> m_templates;
    QHash<QString, QString> m_template_owners;

    QString m_logging_mode;
    QHash<QString, WriterPlugin> m_writer_plugins;

    struct WriterEntry
    {
        std::shared_ptr<LogWriter> writer;
        QString owner_id;
    };

    mutable QMutex m_mutex;
    QWaitCondition m_condition;
    QQueue<LogEvent> m_queue;
    QList<WriterEntry> m_writers;
    // Writers unregistered at runtime are handed here for the worker thread to
    // drop, so one that opened a thread-affine resource (a SQL connection) is
    // destroyed on the same thread it was created on rather than on the caller.
    QList<std::shared_ptr<LogWriter>> m_pending_disposal;
    bool m_disposing = false;
    QWaitCondition m_disposed;

    QThread *m_worker = nullptr;
    std::atomic<bool> m_stop{false};
    std::atomic<bool> m_run_maintenance{false};
};

} // namespace akashi
