#pragma once

#include "akashi/database.h"
#include "akashi/log_event.h"
#include "akashi/log_writer.h"

#include <QHash>
#include <QString>

#include <functional>
#include <optional>
#include <utility>

namespace akashi {

class SqlLogWriter : public LogWriter
{
  public:
    // The database is opened with the first line, so on the log's thread.
    explicit SqlLogWriter(const std::function<Database()> &f_open_database);
    ~SqlLogWriter() override;

    QString writerId() const override;
    void write(const LogEntry &f_entry) override;
    void flush() override;

  private:
    bool ensureOpen();
    bool makeTables();
    void loadCaches();
    // 0 when it could not be stored; the next line tries again.
    int typeId(const QString &f_name);
    int identityId(const QString &f_ipid, const QString &f_hwid);

    std::function<Database()> m_open_database;
    Database m_database;
    bool m_in_transaction = false;

    QHash<QString, int> m_type_cache;
    QHash<std::pair<QString, QString>, int> m_identity_cache;
};

} // namespace akashi
