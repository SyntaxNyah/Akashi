#include "sql_logger_plugin.h"

#include "sql_log_writer.h"

QString SqlLoggerPlugin::loggingMode() const
{
    return QStringLiteral("sql");
}

std::unique_ptr<akashi::LogWriter> SqlLoggerPlugin::createLogWriter(akashi::ServerPluginContext &f_context)
{
    // The server creates the file and includes it in maintenance and
    // backups. The writer opens its own connection to it: it runs on the log
    // thread, and a connection stays on one thread.
    const akashi::Database l_database = f_context.database();
    if (!l_database.isOpen()) {
        return nullptr;
    }
    return std::make_unique<akashi::SqlLogWriter>(l_database.opener());
}
