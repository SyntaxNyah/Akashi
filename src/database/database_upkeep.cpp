#include "database/database_upkeep.h"

#include "akashi/database.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>

Q_DECLARE_LOGGING_CATEGORY(databaseLibrary)

namespace akashi {

// Nobody waits for this thread, so it can wait long for the others.
static const int WAIT_TIME = 60000;

static Database openForUpkeep(const QString &f_file)
{
    if (!QFileInfo::exists(f_file)) {
        return {};
    }
    const Database l_database = Database::open(f_file);
    l_database.setWaitTime(WAIT_TIME);
    return l_database;
}

DatabaseUpkeep::DatabaseUpkeep()
{
    m_thread.setMaxThreadCount(1);
}

DatabaseUpkeep::~DatabaseUpkeep()
{
    m_stops = true;
    m_thread.waitForDone();
}

QFuture<int> DatabaseUpkeep::backUp(const QStringList &f_files, const QString &f_folder, int f_keep)
{
    return QtConcurrent::run(&m_thread, [this, f_files, f_folder, f_keep] {
        const QString l_time = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
        const QDir l_folder(f_folder);
        // As many question marks as l_time has digits.
        const QString l_copies_of = QStringLiteral("%1-") + QString(8, u'?') + QLatin1Char('-') + QString(6, u'?') + QStringLiteral(".db");
        int l_copied = 0;
        for (const QString &l_file : f_files) {
            if (m_stops) {
                break;
            }
            const QString l_name = QFileInfo(l_file).completeBaseName();
            if (!openForUpkeep(l_file).copyTo(l_folder.filePath(QStringLiteral("%1-%2.db").arg(l_name, l_time)))) {
                continue;
            }
            ++l_copied;
            // The question marks keep the copies of a database called
            // "name-other" out. Sorted by name, the oldest come first.
            QStringList l_copies = l_folder.entryList({l_copies_of.arg(l_name)}, QDir::Files, QDir::Name);
            while (l_copies.size() > std::max(1, f_keep)) {
                QFile::remove(l_folder.filePath(l_copies.takeFirst()));
            }
        }
        qCInfo(databaseLibrary).noquote() << "Copied" << l_copied << "of" << f_files.size() << "database(s) to" << f_folder;
        return l_copied;
    });
}

QFuture<void> DatabaseUpkeep::tidy(const QStringList &f_files, bool f_compact)
{
    return QtConcurrent::run(&m_thread, [this, f_files, f_compact] {
        for (const QString &l_file : f_files) {
            if (m_stops) {
                break;
            }
            openForUpkeep(l_file).tidy(f_compact);
        }
    });
}

} // namespace akashi
