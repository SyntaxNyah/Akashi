#pragma once

#include "akashi/library_export.h"

#include <QList>
#include <QString>
#include <QStringList>
#include <QVariant>

#include <functional>
#include <memory>
#include <optional>

namespace akashi {

class Database;
struct DatabaseConnection;

// One row that a query found.
class AKASHI_LIBRARY_EXPORT DatabaseRow
{
  public:
    DatabaseRow() = default;
    DatabaseRow(const QStringList &f_names, const QVariantList &f_values);

    // Invalid when there is no such column. Upper and lower case in a name
    // are the same, like in SQL.
    QVariant value(int f_column) const { return m_values.value(f_column); }
    QVariant value(const QString &f_name) const;

    const QStringList &names() const { return m_names; }
    const QVariantList &values() const { return m_values; }

  private:
    QStringList m_names;
    QVariantList m_values;
};

// What a statement changed.
struct DatabaseChange
{
    int rows = 0;      // how many rows
    qint64 new_id = 0; // the id of the row an INSERT added
};

// Brings the tables to a version from the one before.
struct DatabaseStep
{
    int to_version = 0;
    std::function<bool(const Database &)> run;
};

// A connection to one SQLite database. Copies share it, and the last one
// closes it. It only works on the thread that opened it; opener() is for the
// others. Everything that fails is written to the log.
class AKASHI_LIBRARY_EXPORT Database
{
  public:
    enum class Access
    {
        Write,    // makes the file and its folder when they are missing
        ReadOnly, // SQLite itself refuses every change
    };

    // Not open; everything fails.
    Database() = default;
    static Database open(const QString &f_file, Access f_access = Access::Write);

    bool isOpen() const;
    // Why the last thing failed.
    QString lastError() const;
    // Opens the same database again, for the thread that calls it.
    std::function<Database()> opener() const;

    // Runs a query with f_values in the place of each ?. Nothing means that
    // it failed, an empty list that there is no such row.
    std::optional<QList<DatabaseRow>> read(const QString &f_sql, const QVariantList &f_values = {}) const;
    // The same one row at a time, for more than should be in memory at once.
    bool readEach(const QString &f_sql, const QVariantList &f_values, const std::function<void(const DatabaseRow &)> &f_function) const;
    // Runs any other statement. Nothing means that it failed. A null QString
    // is stored as NULL, an empty one as text.
    std::optional<DatabaseChange> change(const QString &f_sql, const QVariantList &f_values = {}) const;

    // Changes between begin() and commit() count all together or, after
    // rollback(), not at all.
    bool begin() const;
    bool commit() const;
    bool rollback() const;

    QStringList tables() const;
    QStringList columns(const QString &f_table) const;

    // The version of the tables, 0 for a new database.
    int version() const;
    bool setVersion(int f_version) const;
    // Runs the steps this database does not have yet, each completely or not
    // at all. The first one that fails ends it, and the version stays where it
    // got to. A database with tables is copied to f_copies first; without a
    // folder that is backups/ next to the file.
    bool update(const QList<DatabaseStep> &f_steps, const QString &f_copies = {}) const;

    // Writes a copy while the database stays in use.
    bool copyTo(const QString &f_file) const;
    // Keeps searches fast and empties the write-ahead log. Compacting also
    // gives free space back, but nobody else can write meanwhile.
    void tidy(bool f_compact) const;

    // How long to wait for another connection that is writing, at first five
    // seconds.
    void setWaitTime(int f_milliseconds) const;

  private:
    std::shared_ptr<DatabaseConnection> m_connection;
};

} // namespace akashi
