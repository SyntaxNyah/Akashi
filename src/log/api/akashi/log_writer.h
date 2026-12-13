#pragma once

#include "akashi/log_entry.h"

#include <QString>

namespace akashi {

// Puts log entries somewhere. Everything except writerId() is called on the
// log's own thread, and the writer is destroyed there too.
class LogWriter
{
  public:
    virtual ~LogWriter() = default;
    virtual QString writerId() const = 0;
    virtual void write(const LogEntry &f_entry) = 0;

    // Called after a batch of entries.
    virtual void flush() {}

    // Called now and then, for tidying up.
    virtual void maintenance() {}
};

} // namespace akashi
