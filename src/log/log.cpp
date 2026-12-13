#include "log/log.h"

#include "shared/thread_assert.h"

#include <QDateTime>
#include <QLoggingCategory>
#include <QRegularExpression>
#include <QThread>

#include <utility>

Q_LOGGING_CATEGORY(logLibrary, "akashi.log")

namespace akashi {

Log::Log(int f_remembered, QObject *parent) :
    QObject(parent),
    m_remembered(f_remembered),
    m_thread(QThread::create([this] { work(); }))
{
    m_thread->start();
}

Log::~Log()
{
    {
        QMutexLocker l_lock(&m_mutex);
        m_stop = true;
        m_work.wakeOne();
    }
    m_thread->wait();
    delete m_thread;
}

void Log::add(LogEntry f_entry)
{
    AKASHI_ASSERT_THREAD_AFFINITY();
    if (f_entry.timestamp == 0) {
        f_entry.timestamp = QDateTime::currentMSecsSinceEpoch();
    }

    QList<LogEntry> &l_recent = m_recent[f_entry.group];
    while (!l_recent.isEmpty() && l_recent.size() >= m_remembered) {
        l_recent.removeFirst();
    }
    if (m_remembered > 0) {
        l_recent.append(f_entry);
    }

    QMutexLocker l_lock(&m_mutex);
    m_waiting.append(std::move(f_entry));
    m_work.wakeOne();
}

QList<LogEntry> Log::recent(const QString &f_group, int f_count) const
{
    AKASHI_ASSERT_THREAD_AFFINITY();
    const QList<LogEntry> l_recent = m_recent.value(f_group);
    return f_count > 0 ? l_recent.last(qMin<qsizetype>(f_count, l_recent.size())) : l_recent;
}

static QString onOneLine(QString f_value)
{
    f_value.replace(QLatin1Char('\r'), QLatin1String("\\r"));
    static const QRegularExpression s_breaks(QStringLiteral("[\\n\\x{0B}\\x{0C}\\x{85}\\x{2028}\\x{2029}]"));
    return f_value.replace(s_breaks, QStringLiteral("\\n"));
}

QString Log::format(const LogEntry &f_entry) const
{
    QString l_template;
    {
        QMutexLocker l_lock(&m_mutex);
        l_template = m_templates.value(f_entry.type).text;
    }

    // In one go: a value that looks like a placeholder must not be filled in.
    static const QRegularExpression s_placeholder(QStringLiteral("\\{([a-z_]+)\\}"));
    QString l_line;
    qsizetype l_end = 0;
    auto l_matches = s_placeholder.globalMatch(l_template);
    while (l_matches.hasNext()) {
        const QRegularExpressionMatch l_match = l_matches.next();
        const QString l_name = l_match.captured(1);
        l_line += QStringView(l_template).mid(l_end, l_match.capturedStart() - l_end);
        l_end = l_match.capturedEnd();
        if (l_name == QLatin1String("timestamp")) {
            l_line += QDateTime::fromMSecsSinceEpoch(f_entry.timestamp).toString(QStringLiteral("ddd MMMM d yyyy | hh:mm:ss"));
        }
        else if (const auto l_value = f_entry.values.constFind(l_name); l_value != f_entry.values.constEnd()) {
            l_line += onOneLine(*l_value);
        }
        else {
            l_line += l_match.captured();
        }
    }
    l_line += QStringView(l_template).mid(l_end);
    return l_line;
}

void Log::setTemplate(const QString &f_type, const QString &f_template, const QString &f_owner_id)
{
    QMutexLocker l_lock(&m_mutex);
    m_templates.insert(f_type, {f_template, f_owner_id});
}

bool Log::hasTemplate(const QString &f_type) const
{
    QMutexLocker l_lock(&m_mutex);
    return m_templates.contains(f_type);
}

bool Log::addWriter(std::shared_ptr<LogWriter> f_writer, const QString &f_owner_id)
{
    AKASHI_ASSERT_THREAD_AFFINITY();
    const QString l_id = f_writer->writerId();
    QMutexLocker l_lock(&m_mutex);
    for (const WriterEntry &l_entry : std::as_const(m_writers)) {
        if (l_entry.writer->writerId() == l_id) {
            qCWarning(logLibrary) << "Refused log writer" << l_id << "from" << f_owner_id
                                  << "- the id is already registered by" << l_entry.owner_id;
            return false;
        }
    }
    m_writers.append({std::move(f_writer), f_owner_id});
    return true;
}

void Log::removeWriters(const QString &f_owner_id)
{
    AKASHI_ASSERT_THREAD_AFFINITY();
    QMutexLocker l_lock(&m_mutex);
    for (auto l_entry = m_writers.begin(); l_entry != m_writers.end();) {
        if (l_entry->owner_id == f_owner_id) {
            m_retired.append(std::move(l_entry->writer));
            l_entry = m_writers.erase(l_entry);
        }
        else {
            ++l_entry;
        }
    }
    m_work.wakeOne();
    while (!m_retired.isEmpty() || m_retiring) {
        m_removed.wait(&m_mutex);
    }
}

void Log::unregisterAll(const QString &f_owner_id)
{
    removeWriters(f_owner_id);
    QMutexLocker l_lock(&m_mutex);
    removeOwnedBy(m_templates, f_owner_id);
}

void Log::runMaintenance()
{
    QMutexLocker l_lock(&m_mutex);
    m_maintenance = true;
    m_work.wakeOne();
}

QList<std::weak_ptr<LogWriter>> Log::writersOf(const QString &f_owner_id) const
{
    QMutexLocker l_lock(&m_mutex);
    QList<std::weak_ptr<LogWriter>> l_writers;
    for (const WriterEntry &l_entry : m_writers) {
        if (l_entry.owner_id == f_owner_id) {
            l_writers.append(l_entry.writer);
        }
    }
    return l_writers;
}

void Log::work()
{
    bool l_stop = false;
    while (!l_stop) {
        QList<LogEntry> l_entries;
        QList<WriterEntry> l_writers;
        QList<std::shared_ptr<LogWriter>> l_retired;
        bool l_maintenance = false;
        {
            QMutexLocker l_lock(&m_mutex);
            while (m_waiting.isEmpty() && m_retired.isEmpty() && !m_maintenance && !m_stop) {
                m_work.wait(&m_mutex);
            }
            l_stop = m_stop;
            l_entries.swap(m_waiting);
            l_maintenance = std::exchange(m_maintenance, false);
            l_retired.swap(m_retired);
            m_retiring = !l_retired.isEmpty();
            l_writers = m_writers;
            if (l_stop) {
                // The last round; the writers go with it.
                m_writers.clear();
            }
        }

        // Entries from before a writer was removed still belong to it.
        for (const std::shared_ptr<LogWriter> &l_writer : std::as_const(l_retired)) {
            l_writers.append({l_writer, {}});
        }
        if (!l_entries.isEmpty()) {
            for (const WriterEntry &l_writer : std::as_const(l_writers)) {
                for (const LogEntry &l_entry : std::as_const(l_entries)) {
                    l_writer.writer->write(l_entry);
                }
                l_writer.writer->flush();
            }
        }
        if (l_maintenance) {
            for (const WriterEntry &l_writer : std::as_const(l_writers)) {
                l_writer.writer->maintenance();
            }
        }

        // Destroyed here, before anyone waiting hears that they are gone.
        l_writers.clear();
        if (!l_retired.isEmpty()) {
            l_retired.clear();
            QMutexLocker l_lock(&m_mutex);
            m_retiring = false;
            m_removed.wakeAll();
        }
    }
}

} // namespace akashi
