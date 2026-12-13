#pragma once

// Server internals: this can change with any server build. A plugin that
// includes it lists "internals" in its plugin.json and is rebuilt with every
// server.

#include "akashi/library_export.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QString>
#include <QStringList>

#include <optional>

namespace akashi {

// Every line of a text file without the space around it, empty ones
// included. A missing file has no lines.
AKASHI_LIBRARY_EXPORT QStringList readLines(const QString &f_path);

// The same for a file with one entry per line: skips empty lines and
// comments, which start with #.
AKASHI_LIBRARY_EXPORT QStringList readEntries(const QString &f_path);

// Parses JSON. When that fails, f_error says why.
AKASHI_LIBRARY_EXPORT std::optional<QJsonDocument> parseJson(const QByteArray &f_data, QString *f_error = nullptr);
// The same for JSON that has to be an object.
AKASHI_LIBRARY_EXPORT std::optional<QJsonObject> parseJsonObject(const QByteArray &f_data, QString *f_error = nullptr);

enum class IfMissing
{
    Ignore,
    Warn,
};

// Reads a JSON file. The log says when it cannot be used, with f_what naming
// its content, as in "banned ASNs".
AKASHI_LIBRARY_EXPORT std::optional<QJsonDocument> readJson(const QString &f_path, const QString &f_what, IfMissing f_if_missing = IfMissing::Ignore);
// The same for a file that has to hold an object.
AKASHI_LIBRARY_EXPORT std::optional<QJsonObject> readJsonObject(const QString &f_path, const QString &f_what, IfMissing f_if_missing = IfMissing::Ignore);

// A safe file name made from user input, or nothing when it holds anything
// but letters, numbers, dashes and underscores.
AKASHI_LIBRARY_EXPORT std::optional<QString> sanitizedFileName(const QString &f_name);

// The full path of something in a folder, or nothing when it leads out of it.
AKASHI_LIBRARY_EXPORT std::optional<QString> pathInside(const QString &f_folder, const QString &f_relative_path);

// True when the disk keeps its safety margin of free space after writing
// f_bytes to f_path. A disk that cannot be read counts as full.
AKASHI_LIBRARY_EXPORT bool hasSpaceFor(const QString &f_path, qint64 f_bytes);

// Writes the whole file or nothing, and creates its folder. Returns why it
// was refused, or nothing when it worked.
AKASHI_LIBRARY_EXPORT std::optional<QString> writeFile(const QString &f_path, const QByteArray &f_data);

} // namespace akashi
