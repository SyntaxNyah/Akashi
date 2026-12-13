#include "modbot_worker.h"

namespace akashi::modbot {

BoundedEventQueue::BoundedEventQueue(int f_capacity) :
    m_capacity(f_capacity > 0 ? f_capacity : 1)
{}

bool BoundedEventQueue::enqueue(const Event &f_event)
{
    QMutexLocker l_lock(&m_mutex);
    if (m_closed) {
        return true;
    }
    bool l_kept_everything = true;
    if (m_events.size() >= m_capacity) {
        m_events.removeFirst();
        m_dropped++;
        l_kept_everything = false;
    }
    m_events.append(f_event);
    m_wake.wakeOne();
    return l_kept_everything;
}

QList<Event> BoundedEventQueue::waitAndDrain()
{
    QMutexLocker l_lock(&m_mutex);
    while (m_events.isEmpty() && !m_closed) {
        m_wake.wait(&m_mutex);
    }
    QList<Event> l_batch;
    l_batch.swap(m_events);
    return l_batch;
}

void BoundedEventQueue::close()
{
    QMutexLocker l_lock(&m_mutex);
    m_closed = true;
    m_wake.wakeAll();
}

int BoundedEventQueue::droppedCount() const
{
    QMutexLocker l_lock(&m_mutex);
    return m_dropped;
}

IncidentStore::IncidentStore(const Database &f_database) :
    m_database(f_database)
{
    m_database.change(QStringLiteral(
        "CREATE TABLE IF NOT EXISTS incidents ("
        "id INTEGER PRIMARY KEY, "
        "epoch INTEGER NOT NULL, "
        "ipid TEXT NOT NULL, "
        "kind TEXT NOT NULL, "
        "reason TEXT)"));
    m_database.change(QStringLiteral("CREATE INDEX IF NOT EXISTS idx_incidents_ipid ON incidents(ipid, epoch)"));
}

int IncidentStore::incidentCount(const QString &f_ipid) const
{
    const auto l_rows = m_database.read(QStringLiteral("SELECT COUNT(*) FROM incidents WHERE ipid = ?"), {f_ipid});
    return l_rows && !l_rows->isEmpty() ? l_rows->constFirst().value(0).toInt() : 0;
}

void IncidentStore::record(qint64 f_epoch, const QString &f_ipid, const QString &f_kind, const QString &f_reason)
{
    m_database.change(QStringLiteral("INSERT INTO incidents(epoch, ipid, kind, reason) VALUES(?, ?, ?, ?)"), {f_epoch, f_ipid, f_kind, f_reason});
}

static QString verdictKindName(Verdict::Action f_action)
{
    switch (f_action) {
    case Verdict::Action::Warn:
        return QStringLiteral("warn");
    case Verdict::Action::Mute:
        return QStringLiteral("mute");
    case Verdict::Action::Kick:
        return QStringLiteral("kick");
    }
    return QStringLiteral("warn");
}

Worker::Worker(const Config &f_config, const std::function<Database()> &f_open_database, QObject *parent) :
    QThread(parent),
    m_config(f_config),
    m_open_database(f_open_database),
    m_queue(1024)
{}

void Worker::stop()
{
    m_queue.close();
    wait();
}

void Worker::run()
{
    // A connection works only on the thread that opened it.
    IncidentStore l_store(m_open_database());
    Rules l_rules(m_config);

    while (true) {
        const QList<Event> l_batch = m_queue.waitAndDrain();
        if (l_batch.isEmpty()) {
            break;
        }
        for (const Event &l_event : l_batch) {
            // Human moderation feeds the history the ladder climbs on.
            if (l_event.kind == Event::Kind::BanIssued) {
                l_store.record(l_event.epoch, l_event.ipid, QStringLiteral("ban"), l_event.message);
                continue;
            }
            if (l_event.kind == Event::Kind::KickIssued) {
                l_store.record(l_event.epoch, l_event.ipid, QStringLiteral("kick"), l_event.message);
                continue;
            }

            const int l_prior = l_store.incidentCount(l_event.ipid);
            const QList<Verdict> l_verdicts = l_rules.analyze(l_event, l_prior);
            for (const Verdict &l_verdict : l_verdicts) {
                l_store.record(l_event.epoch, l_verdict.ipid, verdictKindName(l_verdict.action), l_verdict.reason);
                Q_EMIT verdictReady(l_verdict);
            }
        }
    }
}

} // namespace akashi::modbot
