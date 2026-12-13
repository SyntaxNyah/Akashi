#pragma once

// Server internals: this can change with any server build. A plugin that
// includes it lists "internals" in its plugin.json and is rebuilt with every
// server.

#include "akashi/library_export.h"

#include <QFuture>
#include <QString>
#include <QStringList>
#include <QThreadPool>

#include <atomic>

namespace akashi {

// Copies and tidies database files on a thread of its own, one after the
// other, so the rest of the program goes on. It opens its own connection to
// each file.
class AKASHI_LIBRARY_EXPORT DatabaseUpkeep
{
  public:
    DatabaseUpkeep();
    // Waits for the file it works on and leaves out the others.
    ~DatabaseUpkeep();

    // Copies each file to f_folder with the time in its name, and keeps the
    // newest f_keep copies of each. The result is how many it copied.
    QFuture<int> backUp(const QStringList &f_files, const QString &f_folder, int f_keep);
    // Database::tidy() for each file.
    QFuture<void> tidy(const QStringList &f_files, bool f_compact);

  private:
    QThreadPool m_thread;
    std::atomic_bool m_stops = false;
};

} // namespace akashi
