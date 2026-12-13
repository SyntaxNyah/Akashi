#pragma once

#include <QHash>
#include <QString>

namespace akashi {

// One thing that happened, the way the log keeps it. What the values are
// called is up to the program; its templates ask for them by these names.
struct LogEntry
{
    // Milliseconds since 1970. The log fills it in when it is 0.
    qint64 timestamp = 0;

    // What kind of thing happened; picks the template.
    QString type;

    // What it belongs to, like a room. The log keeps the latest entries of
    // each group and can write each group to its own file.
    QString group;

    QHash<QString, QString> values;
};

} // namespace akashi
