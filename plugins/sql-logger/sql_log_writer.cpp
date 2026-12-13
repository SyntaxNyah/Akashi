#include "sql_log_writer.h"

#include "akashi/logging_categories.h"

#include <algorithm>

namespace akashi {

// Nobody waits for the log's thread, so it can wait long while the database
// is tidied.
static const int WAIT_TIME = 60000;

static QVariant textOrNull(const QString &f_text) { return f_text.isEmpty() ? QVariant() : f_text; }
static QVariant idOrNull(int f_id) { return f_id > 0 ? QVariant(f_id) : QVariant(); }

SqlLogWriter::SqlLogWriter(const std::function<Database()> &f_open_database) :
    m_open_database(f_open_database)
{}

SqlLogWriter::~SqlLogWriter()
{
    flush();
}

QString SqlLogWriter::writerId() const
{
    return QStringLiteral("akashi.writer.sql");
}

void SqlLogWriter::write(const LogEntry &f_entry)
{
    const LogEvent l_event = LogEvent::fromEntry(f_entry);
    if (!ensureOpen()) {
        return;
    }
    if (!m_in_transaction) {
        m_in_transaction = m_database.begin();
    }

    const int l_identity_id = l_event.ipid.isEmpty() ? 0 : identityId(l_event.ipid, l_event.hwid);
    if (l_event.type == QStringLiteral("connect")) {
        m_database.change(QStringLiteral("INSERT INTO connections(timestamp, identity_id, ipid, hwid, client_id, target_ipid) VALUES(?, ?, ?, ?, ?, ?)"),
                          {l_event.timestamp, idOrNull(l_identity_id), textOrNull(l_event.ipid), textOrNull(l_event.hwid),
                           textOrNull(l_event.client_id), textOrNull(l_event.target_ipid)});
        return;
    }
    m_database.change(QStringLiteral("INSERT INTO events(timestamp, type_id, identity_id, area, ipid, hwid, client_id, "
                                     "char_name, ooc_name, message, args, moderator, target_ipid, duration, success) "
                                     "VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)"),
                      {l_event.timestamp, typeId(l_event.type), idOrNull(l_identity_id), textOrNull(l_event.area),
                       textOrNull(l_event.ipid), textOrNull(l_event.hwid), textOrNull(l_event.client_id),
                       textOrNull(l_event.char_name), textOrNull(l_event.ooc_name), textOrNull(l_event.message),
                       textOrNull(l_event.args), textOrNull(l_event.moderator), textOrNull(l_event.target_ipid),
                       textOrNull(l_event.duration), l_event.success ? 1 : 0});
}

void SqlLogWriter::flush()
{
    if (m_in_transaction) {
        m_database.commit();
        m_in_transaction = false;
    }
}

bool SqlLogWriter::ensureOpen()
{
    if (m_database.isOpen()) {
        return true;
    }
    m_database = m_open_database();
    m_database.setWaitTime(WAIT_TIME);
    if (!m_database.isOpen() || !makeTables()) {
        qCCritical(akashiLog) << "SqlLogWriter: the database cannot be used:" << m_database.lastError();
        m_database = Database();
        return false;
    }
    loadCaches();
    return true;
}

bool SqlLogWriter::makeTables()
{
    static const QStringList s_version_1{
        QStringLiteral("CREATE TABLE IF NOT EXISTS identities ("
                       "id INTEGER PRIMARY KEY, "
                       "ipid TEXT NOT NULL, "
                       "hwid TEXT NOT NULL DEFAULT '', "
                       "UNIQUE(ipid, hwid))"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS connections ("
                       "id INTEGER PRIMARY KEY, "
                       "timestamp INTEGER NOT NULL, "
                       "identity_id INTEGER, "
                       "ipid TEXT, "
                       "hwid TEXT, "
                       "client_id TEXT, "
                       "target_ipid TEXT)"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS event_types ("
                       "id INTEGER PRIMARY KEY, "
                       "name TEXT NOT NULL UNIQUE)"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS events ("
                       "id INTEGER PRIMARY KEY, "
                       "timestamp INTEGER NOT NULL, "
                       "type_id INTEGER NOT NULL, "
                       "identity_id INTEGER, "
                       "area TEXT, "
                       "ipid TEXT, "
                       "hwid TEXT, "
                       "client_id TEXT, "
                       "char_name TEXT, "
                       "ooc_name TEXT, "
                       "message TEXT, "
                       "args TEXT, "
                       "moderator TEXT, "
                       "target_ipid TEXT, "
                       "duration TEXT, "
                       "success INTEGER NOT NULL DEFAULT 1)"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_connections_identity ON connections(identity_id, timestamp)"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_connections_ipid ON connections(ipid, timestamp)"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_connections_hwid ON connections(hwid, timestamp)"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_events_identity ON events(identity_id, timestamp)"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_events_ipid ON events(ipid, timestamp)"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_events_hwid ON events(hwid, timestamp)"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_events_area ON events(area, timestamp)"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_events_type ON events(type_id, timestamp)"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_events_moderator ON events(moderator, timestamp)"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_events_target ON events(target_ipid, timestamp)"),
    };
    return m_database.update({{1, [](const Database &f_database) {
                                   return std::all_of(s_version_1.begin(), s_version_1.end(), [&](const QString &f_sql) { return f_database.change(f_sql).has_value(); });
                               }}});
}

void SqlLogWriter::loadCaches()
{
    m_type_cache.clear();
    m_identity_cache.clear();
    m_database.readEach(QStringLiteral("SELECT id, name FROM event_types"), {}, [this](const DatabaseRow &f_row) {
        m_type_cache.insert(f_row.value(1).toString(), f_row.value(0).toInt());
    });
    m_database.readEach(QStringLiteral("SELECT id, ipid, hwid FROM identities"), {}, [this](const DatabaseRow &f_row) {
        m_identity_cache.insert({f_row.value(1).toString(), f_row.value(2).toString()}, f_row.value(0).toInt());
    });
}

int SqlLogWriter::typeId(const QString &f_name)
{
    if (const int l_known = m_type_cache.value(f_name)) {
        return l_known;
    }
    const auto l_added = m_database.change(QStringLiteral("INSERT INTO event_types(name) VALUES(?)"), {f_name});
    if (!l_added) {
        return 0;
    }
    return *m_type_cache.insert(f_name, static_cast<int>(l_added->new_id));
}

int SqlLogWriter::identityId(const QString &f_ipid, const QString &f_hwid)
{
    // Most events carry no hardware id. The column takes no NULL, which is
    // what a null string is stored as.
    const QString l_hwid = f_hwid.isNull() ? QStringLiteral("") : f_hwid;
    if (const int l_known = m_identity_cache.value({f_ipid, l_hwid})) {
        return l_known;
    }
    const auto l_added = m_database.change(QStringLiteral("INSERT INTO identities(ipid, hwid) VALUES(?, ?)"), {f_ipid, l_hwid});
    if (!l_added) {
        return 0;
    }
    return *m_identity_cache.insert({f_ipid, l_hwid}, static_cast<int>(l_added->new_id));
}

} // namespace akashi
