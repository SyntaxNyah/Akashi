#include "shared/files.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStorageInfo>

Q_LOGGING_CATEGORY(filesLog, "akashi.config")

namespace akashi {

// A write may never push the disk under this much free space.
static const int FREE_MARGIN_PERCENT = 15;

QStringList readLines(const QString &f_path)
{
    QStringList l_lines;
    QFile l_file(f_path);
    if (!l_file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return l_lines;
    }
    while (!l_file.atEnd()) {
        l_lines.append(QString::fromUtf8(l_file.readLine()).trimmed());
    }
    return l_lines;
}

QStringList readEntries(const QString &f_path)
{
    QStringList l_lines = readLines(f_path);
    l_lines.removeIf([](const QString &f_line) { return f_line.isEmpty() || f_line.startsWith(QLatin1Char('#')); });
    return l_lines;
}

std::optional<QJsonDocument> parseJson(const QByteArray &f_data, QString *f_error)
{
    QJsonParseError l_error;
    const QJsonDocument l_document = QJsonDocument::fromJson(f_data, &l_error);
    if (l_error.error != QJsonParseError::NoError) {
        if (f_error) {
            *f_error = QStringLiteral("%1 at character %2").arg(l_error.errorString()).arg(l_error.offset);
        }
        return std::nullopt;
    }
    return l_document;
}

std::optional<QJsonObject> parseJsonObject(const QByteArray &f_data, QString *f_error)
{
    const std::optional<QJsonDocument> l_document = parseJson(f_data, f_error);
    if (!l_document) {
        return std::nullopt;
    }
    if (!l_document->isObject()) {
        if (f_error) {
            *f_error = QStringLiteral("it does not hold a JSON object");
        }
        return std::nullopt;
    }
    return l_document->object();
}

// Reads the file and hands it to one of the two parsers above.
template <typename Parser>
static auto readWith(Parser f_parser, const QString &f_path, const QString &f_what, IfMissing f_if_missing)
{
    QString l_error;
    decltype(f_parser(QByteArray(), &l_error)) l_result;
    QFile l_file(f_path);
    if (l_file.open(QIODevice::ReadOnly)) {
        l_result = f_parser(l_file.readAll(), &l_error);
    }
    else if (f_if_missing == IfMissing::Warn || QFileInfo::exists(f_path)) {
        l_error = l_file.errorString();
    }
    if (!l_error.isEmpty()) {
        qCWarning(filesLog).noquote() << "Unable to load" << f_what << "from" << f_path << "- nothing in it is used. Error:" << l_error;
    }
    return l_result;
}

std::optional<QJsonDocument> readJson(const QString &f_path, const QString &f_what, IfMissing f_if_missing)
{
    return readWith(parseJson, f_path, f_what, f_if_missing);
}

std::optional<QJsonObject> readJsonObject(const QString &f_path, const QString &f_what, IfMissing f_if_missing)
{
    return readWith(parseJsonObject, f_path, f_what, f_if_missing);
}

std::optional<QString> sanitizedFileName(const QString &f_name)
{
    const QString l_trimmed = f_name.trimmed().toLower();
    static const QRegularExpression l_allowed("^[a-z0-9_-]+$");
    if (l_allowed.match(l_trimmed).hasMatch()) {
        return l_trimmed;
    }
    return std::nullopt;
}

std::optional<QString> pathInside(const QString &f_folder, const QString &f_relative_path)
{
    const QString l_folder = QDir::cleanPath(QDir(f_folder).absolutePath());
    const QString l_path = QDir::cleanPath(QDir(l_folder).absoluteFilePath(f_relative_path));
    if (l_path == l_folder || l_path.startsWith(l_folder + "/")) {
        return l_path;
    }
    return std::nullopt;
}

bool hasSpaceFor(const QString &f_path, qint64 f_bytes)
{
    // The target may not exist yet; the volume is that of the nearest
    // existing ancestor.
    QString l_probe = QFileInfo(f_path).absolutePath();
    while (!QDir(l_probe).exists()) {
        const QString l_parent = QFileInfo(l_probe).absolutePath();
        if (l_parent == l_probe) {
            break;
        }
        l_probe = l_parent;
    }
    const QStorageInfo l_volume(l_probe);
    if (!l_volume.isValid() || l_volume.bytesTotal() <= 0) {
        return false;
    }
    return l_volume.bytesAvailable() - f_bytes >= l_volume.bytesTotal() * FREE_MARGIN_PERCENT / 100;
}

std::optional<QString> writeFile(const QString &f_path, const QByteArray &f_data)
{
    QDir().mkpath(QFileInfo(f_path).absolutePath());
    if (!hasSpaceFor(f_path, f_data.size())) {
        return QStringLiteral("Refusing to write %1: the disk would drop under its %2% free-space margin.")
            .arg(f_path)
            .arg(FREE_MARGIN_PERCENT);
    }
    QSaveFile l_file(f_path);
    if (!l_file.open(QIODevice::WriteOnly)) {
        return QStringLiteral("Could not open %1 for writing: %2").arg(f_path, l_file.errorString());
    }
    l_file.write(f_data);
    if (!l_file.commit()) {
        return QStringLiteral("Could not finish writing %1: %2").arg(f_path, l_file.errorString());
    }
    return std::nullopt;
}

} // namespace akashi
