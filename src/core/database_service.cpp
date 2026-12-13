#include "core/database_service.h"

#include "akashi/logging_categories.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocale>

namespace akashi {

static const QString MAIN_SOURCE = QStringLiteral("main");

DatabaseService::DatabaseService(const QString &f_data_root, QObject *parent) :
    QObject(parent),
    m_data_root(f_data_root)
{}

QString DatabaseService::serviceId() const
{
    return QStringLiteral("akashi.database");
}

ServiceVersion DatabaseService::serviceVersion() const
{
    return {2, 0, 0};
}

bool DatabaseService::open(const QString &f_legacy_path)
{
    QDir().mkpath(m_data_root);
    const QString l_path = m_data_root + QStringLiteral("/akashi.db");

    // A database from the legacy location is copied once, the original stays as a backup.
    if (!QFileInfo::exists(l_path) && !f_legacy_path.isEmpty() && QFileInfo::exists(f_legacy_path)) {
        QFile::copy(f_legacy_path, l_path);
        qCInfo(akashiDb) << "Copied" << f_legacy_path << "to" << l_path;
    }
    m_database = Database::open(l_path);
    return m_database.isOpen();
}

// A name is one file in the plugins folder and leads nowhere else.
static bool isFileName(const QString &f_name)
{
    return !f_name.isEmpty() && !f_name.contains(QLatin1Char('/')) && !f_name.contains(QLatin1Char('\\'));
}

Database DatabaseService::openPluginDatabase(const QString &f_plugin_id) const
{
    return isFileName(f_plugin_id) ? Database::open(m_data_root + QStringLiteral("/plugins/%1.db").arg(f_plugin_id)) : Database();
}

Database DatabaseService::openReader(const QString &f_source) const
{
    if (f_source.isEmpty() || f_source == MAIN_SOURCE) {
        return Database::open(m_data_root + QStringLiteral("/akashi.db"), Database::Access::ReadOnly);
    }
    return isFileName(f_source) ? Database::open(m_data_root + QStringLiteral("/plugins/%1.db").arg(f_source), Database::Access::ReadOnly) : Database();
}

QString DatabaseService::backupFolder() const
{
    return m_data_root + QStringLiteral("/backups");
}

QStringList DatabaseService::files() const
{
    QStringList l_files{m_data_root + QStringLiteral("/akashi.db")};
    const QDir l_plugins(m_data_root + QStringLiteral("/plugins"));
    for (const QString &l_name : l_plugins.entryList({QStringLiteral("*.db")}, QDir::Files, QDir::Name)) {
        l_files.append(l_plugins.filePath(l_name));
    }
    return l_files;
}

QFuture<void> DatabaseService::runMaintenance(bool f_vacuum)
{
    Q_EMIT maintenanceTriggered();
    return m_upkeep.tidy(files(), f_vacuum);
}

QFuture<int> DatabaseService::runBackups(int f_keep)
{
    return m_upkeep.backUp(files(), backupFolder(), f_keep);
}

QStringList DatabaseService::overview() const
{
    const QLocale l_locale;
    QStringList l_lines;
    for (const QString &l_file : files()) {
        const QFileInfo l_info(l_file);
        const QFileInfo l_wal(l_file + QStringLiteral("-wal"));
        l_lines.append(QStringLiteral("%1 | %2 | WAL %3 | schema v%4")
                           .arg(l_info.filePath(),
                                l_locale.formattedDataSize(l_info.size()),
                                l_wal.exists() ? l_locale.formattedDataSize(l_wal.size()) : QStringLiteral("0 B"))
                           .arg(Database::open(l_file, Database::Access::ReadOnly).version()));
    }
    return l_lines;
}

} // namespace akashi
