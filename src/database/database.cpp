#include "akashi/database.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QThread>

#include <algorithm>
#include <atomic>
#include <iterator>
#include <utility>

Q_LOGGING_CATEGORY(databaseLibrary, "akashi.db")

namespace akashi {

static const int WAIT_TIME = 5000;
// How long emptying the write-ahead log may hold up everybody who writes.
static const int CHECKPOINT_WAIT_TIME = 100;

struct DatabaseConnection
{
    QString name;
    QString file;
    Database::Access access = Database::Access::Write;
    QSqlDatabase sql;
    QString error;
    const QThread *thread = QThread::currentThread();
    // Nothing in it would be lost, or there is a copy already.
    bool is_safe_to_update = false;

    ~DatabaseConnection()
    {
        sql.close();
        sql = QSqlDatabase();
        QSqlDatabase::removeDatabase(name);
    }

    bool fail(const QString &f_what, const QSqlError &f_error)
    {
        error = f_error.text();
        qCWarning(databaseLibrary).noquote() << QFileInfo(file).fileName() + QLatin1String(": ") + f_what + QLatin1String(" failed:") << error;
        return false;
    }

    // Runs f_sql in f_query. False when it did not work.
    bool run(QSqlQuery &f_query, const QString &f_sql, const QVariantList &f_values)
    {
        if (!f_query.prepare(f_sql)) {
            return fail(f_sql, f_query.lastError());
        }
        for (const QVariant &l_value : f_values) {
            f_query.addBindValue(l_value);
        }
        return f_query.exec() || fail(f_sql, f_query.lastError());
    }
};

// The connection when it can be used here, or null.
static DatabaseConnection *usable(const std::shared_ptr<DatabaseConnection> &f_connection)
{
    if (!f_connection || !f_connection->sql.isOpen()) {
        return nullptr;
    }
    if (f_connection->thread != QThread::currentThread()) {
        qCCritical(databaseLibrary).noquote() << f_connection->file << "was opened on another thread. Open it again with opener().";
        return nullptr;
    }
    return f_connection.get();
}

DatabaseRow::DatabaseRow(const QStringList &f_names, const QVariantList &f_values) :
    m_names(f_names),
    m_values(f_values)
{}

QVariant DatabaseRow::value(const QString &f_name) const
{
    for (int i = 0; i < m_names.size(); ++i) {
        if (m_names.at(i).compare(f_name, Qt::CaseInsensitive) == 0) {
            return m_values.value(i);
        }
    }
    return {};
}

Database Database::open(const QString &f_file, Access f_access)
{
    if (f_file != QLatin1String(":memory:")) {
        if (f_access == Access::ReadOnly && !QFileInfo::exists(f_file)) {
            return {};
        }
        QDir().mkpath(QFileInfo(f_file).absolutePath());
    }

    static std::atomic_int s_count = 0;
    Database l_database;
    l_database.m_connection = std::make_shared<DatabaseConnection>();
    DatabaseConnection &l_connection = *l_database.m_connection;
    l_connection.name = QStringLiteral("akashi_%1").arg(++s_count);
    l_connection.file = f_file;
    l_connection.access = f_access;
    l_connection.sql = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), l_connection.name);
    l_connection.sql.setDatabaseName(f_file);
    if (f_access == Access::ReadOnly) {
        l_connection.sql.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY"));
    }
    if (!l_connection.sql.open()) {
        l_connection.fail(QStringLiteral("opening it"), l_connection.sql.lastError());
        return l_database;
    }
    l_database.setWaitTime(WAIT_TIME);
    if (f_access == Access::Write) {
        // With a write-ahead log nobody who reads waits for somebody who writes.
        l_database.change(QStringLiteral("PRAGMA journal_mode = WAL"));
        l_database.change(QStringLiteral("PRAGMA synchronous = NORMAL"));
    }
    return l_database;
}

bool Database::isOpen() const
{
    return m_connection && m_connection->sql.isOpen();
}

QString Database::lastError() const
{
    return m_connection ? m_connection->error : QStringLiteral("The database is not open.");
}

std::function<Database()> Database::opener() const
{
    if (!m_connection) {
        return [] { return Database(); };
    }
    return [l_file = m_connection->file, l_access = m_connection->access] { return Database::open(l_file, l_access); };
}

bool Database::readEach(const QString &f_sql, const QVariantList &f_values, const std::function<void(const DatabaseRow &)> &f_function) const
{
    DatabaseConnection *l_connection = usable(m_connection);
    if (!l_connection) {
        return false;
    }
    QSqlQuery l_query(l_connection->sql);
    l_query.setForwardOnly(true);
    if (!l_connection->run(l_query, f_sql, f_values)) {
        return false;
    }
    QStringList l_names;
    const QSqlRecord l_record = l_query.record();
    for (int i = 0; i < l_record.count(); ++i) {
        l_names.append(l_record.fieldName(i));
    }
    while (l_query.next()) {
        QVariantList l_values;
        l_values.reserve(l_names.size());
        for (int i = 0; i < l_names.size(); ++i) {
            l_values.append(l_query.value(i));
        }
        f_function(DatabaseRow(l_names, l_values));
    }
    // It can also fail after the first rows.
    return !l_query.lastError().isValid() || l_connection->fail(f_sql, l_query.lastError());
}

std::optional<QList<DatabaseRow>> Database::read(const QString &f_sql, const QVariantList &f_values) const
{
    QList<DatabaseRow> l_rows;
    if (!readEach(f_sql, f_values, [&l_rows](const DatabaseRow &f_row) { l_rows.append(f_row); })) {
        return std::nullopt;
    }
    return l_rows;
}

std::optional<DatabaseChange> Database::change(const QString &f_sql, const QVariantList &f_values) const
{
    DatabaseConnection *l_connection = usable(m_connection);
    if (!l_connection) {
        return std::nullopt;
    }
    QSqlQuery l_query(l_connection->sql);
    if (!l_connection->run(l_query, f_sql, f_values)) {
        return std::nullopt;
    }
    return DatabaseChange{l_query.numRowsAffected(), l_query.lastInsertId().toLongLong()};
}

bool Database::begin() const
{
    DatabaseConnection *l_connection = usable(m_connection);
    return l_connection && (l_connection->sql.transaction() || l_connection->fail(QStringLiteral("starting a transaction"), l_connection->sql.lastError()));
}

bool Database::commit() const
{
    DatabaseConnection *l_connection = usable(m_connection);
    return l_connection && (l_connection->sql.commit() || l_connection->fail(QStringLiteral("ending a transaction"), l_connection->sql.lastError()));
}

bool Database::rollback() const
{
    DatabaseConnection *l_connection = usable(m_connection);
    return l_connection && (l_connection->sql.rollback() || l_connection->fail(QStringLiteral("undoing a transaction"), l_connection->sql.lastError()));
}

QStringList Database::tables() const
{
    const DatabaseConnection *l_connection = usable(m_connection);
    return l_connection ? l_connection->sql.tables() : QStringList();
}

QStringList Database::columns(const QString &f_table) const
{
    QStringList l_names;
    if (const DatabaseConnection *l_connection = usable(m_connection)) {
        const QSqlRecord l_record = l_connection->sql.record(f_table);
        for (int i = 0; i < l_record.count(); ++i) {
            l_names.append(l_record.fieldName(i));
        }
    }
    return l_names;
}

int Database::version() const
{
    const auto l_rows = read(QStringLiteral("PRAGMA user_version"));
    return l_rows && !l_rows->isEmpty() ? l_rows->constFirst().value(0).toInt() : 0;
}

bool Database::setVersion(int f_version) const
{
    return change(QStringLiteral("PRAGMA user_version = %1").arg(f_version)).has_value();
}

// A copy of the database as it was before an update.
static bool copyBeforeUpdate(const Database &f_database, const QString &f_file, int f_version, const QString &f_folder)
{
    const QFileInfo l_file(f_file);
    if (!l_file.isFile()) {
        return true; // only in memory
    }
    const QDir l_folder(f_folder.isEmpty() ? l_file.absoluteDir().filePath(QStringLiteral("backups")) : f_folder);
    const QString l_copy = l_folder.filePath(QStringLiteral("before-version-%1-%2").arg(QString::number(f_version), l_file.fileName()));
    if (QFileInfo::exists(l_copy)) {
        return true; // from an update that failed, so it is the older one
    }
    if (!f_database.copyTo(l_copy)) {
        qCCritical(databaseLibrary).noquote() << f_file << "could not be copied before the update, so nothing was changed.";
        return false;
    }
    qCInfo(databaseLibrary).noquote() << "Copied" << f_file << "to" << l_copy << "before the update. An older version needs this copy.";
    return true;
}

bool Database::update(const QList<DatabaseStep> &f_steps, const QString &f_copies) const
{
    DatabaseConnection *l_connection = usable(m_connection);
    if (!l_connection) {
        return false;
    }
    const int l_version = version();
    QList<DatabaseStep> l_missing;
    std::copy_if(f_steps.begin(), f_steps.end(), std::back_inserter(l_missing), [l_version](const DatabaseStep &f_step) { return f_step.to_version > l_version; });
    if (l_missing.isEmpty()) {
        return true;
    }
    if (!l_connection->is_safe_to_update && !tables().isEmpty() && !copyBeforeUpdate(*this, l_connection->file, l_missing.constLast().to_version, f_copies)) {
        return false;
    }
    l_connection->is_safe_to_update = true;

    for (const DatabaseStep &l_step : std::as_const(l_missing)) {
        if (!begin()) {
            return false;
        }
        // A later step may need what this one was to do, so the first failure ends it.
        if (!l_step.run(*this) || !setVersion(l_step.to_version) || !commit()) {
            qCCritical(databaseLibrary).noquote() << l_connection->file << "could not be updated to version" << l_step.to_version;
            rollback();
            return false;
        }
    }
    return true;
}

bool Database::copyTo(const QString &f_file) const
{
    if (!usable(m_connection)) {
        return false;
    }
    // The name shows whether a copy is complete, also when the program ends
    // in the middle of it.
    const QString l_part = f_file + QStringLiteral(".part");
    QDir().mkpath(QFileInfo(f_file).absolutePath());
    QFile::remove(l_part);
    if (!change(QStringLiteral("VACUUM INTO ?"), {l_part})) {
        QFile::remove(l_part);
        return false;
    }
    QFile::remove(f_file);
    if (!QFile::rename(l_part, f_file)) {
        qCWarning(databaseLibrary).noquote() << "The copy" << l_part << "could not be renamed to" << f_file;
        return false;
    }
    return true;
}

void Database::tidy(bool f_compact) const
{
    const DatabaseConnection *l_connection = usable(m_connection);
    if (!l_connection) {
        return;
    }
    QElapsedTimer l_time;
    l_time.start();
    if (f_compact) {
        change(QStringLiteral("VACUUM"));
    }
    // A limited look at each index is enough and quick on large tables too.
    change(QStringLiteral("PRAGMA analysis_limit = 400"));
    change(QStringLiteral("ANALYZE"));
    // This waits until nobody reads, and nobody can write meanwhile. If it gets
    // no such moment the log file only stays as large as it is.
    const auto l_wait_time = read(QStringLiteral("PRAGMA busy_timeout"));
    setWaitTime(CHECKPOINT_WAIT_TIME);
    change(QStringLiteral("PRAGMA wal_checkpoint(TRUNCATE)"));
    setWaitTime(l_wait_time && !l_wait_time->isEmpty() ? l_wait_time->constFirst().value(0).toInt() : WAIT_TIME);
    qCInfo(databaseLibrary).noquote() << "Tidied" << l_connection->file << "in" << l_time.elapsed() << "ms";
}

void Database::setWaitTime(int f_milliseconds) const
{
    change(QStringLiteral("PRAGMA busy_timeout = %1").arg(f_milliseconds));
}

} // namespace akashi
