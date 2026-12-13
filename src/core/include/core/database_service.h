#pragma once

// Server internals: this can change with any server build. A plugin that
// includes it lists "internals" in its plugin.json and is rebuilt with every
// server.

#include "akashi/database.h"
#include "akashi/service.h"
#include "akashi_core_export.h"
#include "database/database_upkeep.h"

#include <QFuture>
#include <QObject>
#include <QStringList>

namespace akashi {

// Knows where the databases are: akashi.db of the server and one for each
// plugin, all in the data folder.
class AKASHI_CORE_EXPORT DatabaseService : public QObject, public Service
{
    Q_OBJECT

  public:
    explicit DatabaseService(const QString &f_data_root = QStringLiteral("data"), QObject *parent = nullptr);

    QString serviceId() const override;
    ServiceVersion serviceVersion() const override;

    // Opens the server database, copying a database from the legacy location first if needed.
    bool open(const QString &f_legacy_path = QString());
    const Database &database() const { return m_database; }

    // A new connection to the plugin's own database, plugins/<id>.db.
    Database openPluginDatabase(const QString &f_plugin_id) const;
    // A new read-only connection: "main" or nothing is the server's database,
    // any other name the one of that plugin. Not open when there is none.
    Database openReader(const QString &f_source) const;

    // Where the copies go.
    QString backupFolder() const;

    // Both work on every database there is, also of plugins that do not run,
    // on a thread of their own. Nobody waits for them.
    QFuture<void> runMaintenance(bool f_vacuum);
    // Keeps the newest f_keep copies each; the result is how many it wrote.
    QFuture<int> runBackups(int f_keep);

    // One line per database: path, size, write-ahead log size, version.
    QStringList overview() const;

  Q_SIGNALS:
    // So the log writers tidy up too.
    void maintenanceTriggered();

  private:
    QStringList files() const;

    QString m_data_root;
    Database m_database;
    DatabaseUpkeep m_upkeep;
};

} // namespace akashi
