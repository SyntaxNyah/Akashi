#include "log/text_log_writer.h"

#include "log/log.h"

#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QLoggingCategory>
#include <QRegularExpression>

Q_DECLARE_LOGGING_CATEGORY(logLibrary)

namespace akashi {

TextLogWriter::TextLogWriter(Log *f_log, Mode f_mode, const QString &f_folder, int f_archive_after_days) :
    m_log(f_log),
    m_mode(f_mode),
    m_folder(f_folder),
    m_archive_after_days(f_archive_after_days)
{
}

QString TextLogWriter::writerId() const
{
    return QStringLiteral("akashi.writer.text");
}

// People choose the names of groups, so nothing in one may lead out of the
// folder: everything but letters, numbers, _ and - becomes _.
static QString fileToken(const QString &f_group)
{
    QString l_token = f_group;
    for (QChar &l_char : l_token) {
        if (!l_char.isLetterOrNumber() && l_char != QLatin1Char('-')) {
            l_char = QLatin1Char('_');
        }
    }
    return l_token.isEmpty() ? QStringLiteral("general") : l_token;
}

void TextLogWriter::write(const LogEntry &f_entry)
{
    const Mode l_mode = m_mode;
    if (l_mode == Mode::Off) {
        return;
    }
    QString l_file = QDate::currentDate().toString(QStringLiteral("yyyy-MM-dd")) + QStringLiteral(".log");
    if (l_mode == Mode::FilePerGroup) {
        l_file.prepend(fileToken(f_entry.group) + QLatin1Char('_'));
    }
    append(m_folder, l_file, m_log->format(f_entry) + QLatin1Char('\n'));
}

void TextLogWriter::writeReport(const QString &f_kind, const QString &f_group, const QList<LogEntry> &f_entries)
{
    QString l_text;
    for (const LogEntry &l_entry : f_entries) {
        l_text += m_log->format(l_entry) + QLatin1Char('\n');
    }
    const QString l_time = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd_hhmmss"));
    append(m_folder + QLatin1Char('/') + f_kind, QStringLiteral("report_%1_%2.log").arg(fileToken(f_group), l_time), l_text);
}

void TextLogWriter::append(const QString &f_folder, const QString &f_file, const QString &f_text)
{
    QDir().mkpath(f_folder);
    const QByteArray l_bytes = f_text.toUtf8();
    QFile l_file(f_folder + QLatin1Char('/') + f_file);
    const bool l_written = l_file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text) &&
                           l_file.write(l_bytes) == l_bytes.size() && l_file.flush();

    // One warning for an outage, not one for every line.
    if (l_written == m_failed.exchange(!l_written)) {
        if (l_written) {
            qCInfo(logLibrary) << "TextLogWriter: writing resumed on" << l_file.fileName();
        }
        else {
            qCWarning(logLibrary) << "TextLogWriter: cannot write" << l_file.fileName() << "-" << l_file.errorString();
        }
    }
}

void TextLogWriter::maintenance()
{
    static const QRegularExpression s_date(QStringLiteral("(\\d{4}-\\d{2}-\\d{2})\\.log$"));
    const QDate l_oldest = QDate::currentDate().addDays(-m_archive_after_days);
    QDir l_folder(m_folder);
    int l_moved = 0;
    const QStringList l_files = l_folder.entryList({QStringLiteral("*.log")}, QDir::Files);
    for (const QString &l_file : l_files) {
        const QDate l_date = QDate::fromString(s_date.match(l_file).captured(1), Qt::ISODate);
        if (l_date.isValid() && l_date < l_oldest && l_folder.mkpath(QStringLiteral("archive")) &&
            l_folder.rename(l_file, QStringLiteral("archive/") + l_file)) {
            ++l_moved;
        }
    }
    if (l_moved > 0) {
        qCInfo(logLibrary) << "TextLogWriter: archived" << l_moved << "log files older than" << m_archive_after_days << "days";
    }
}

} // namespace akashi
