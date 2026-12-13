#pragma once

#include "akashi/library_export.h"
#include "akashi/log_writer.h"

#include <QList>
#include <QString>

#include <atomic>

namespace akashi {

class Log;

// Writes the log as text files, one for each day. Old files move to the
// folder "archive" during maintenance.
class AKASHI_LIBRARY_EXPORT TextLogWriter : public LogWriter
{
  public:
    enum class Mode
    {
        Off, // writes nothing by itself; reports still work
        OneFile,
        FilePerGroup,
    };

    TextLogWriter(Log *f_log, Mode f_mode, const QString &f_folder, int f_archive_after_days = 7);

    // From any thread.
    void setMode(Mode f_mode) { m_mode = f_mode; }

    QString writerId() const override;
    void write(const LogEntry &f_entry) override;
    void maintenance() override;

    // Writes these entries to a file of their own, right away and on the
    // calling thread: f_kind is the folder it goes to, f_group part of its name.
    void writeReport(const QString &f_kind, const QString &f_group, const QList<LogEntry> &f_entries);

  private:
    void append(const QString &f_folder, const QString &f_file, const QString &f_text);

    Log *m_log;
    std::atomic<Mode> m_mode;
    QString m_folder;
    int m_archive_after_days;
    std::atomic<bool> m_failed = false;
};

} // namespace akashi
