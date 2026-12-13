#pragma once

// Server internals: this can change with any server build. A plugin that
// includes it lists "internals" in its plugin.json and is rebuilt with every
// server.

#include "akashi/schedule.h"
#include "akashi/service.h"
#include "akashi_core_export.h"
#include "shared/owned_registry.h"

#include <QList>
#include <QObject>

#include <functional>

class QTimer;

namespace akashi {

// Named timed jobs on the main thread: daily and weekly operator jobs,
// and one-shot jobs for things like a sanction that lifts itself. A
// plugin's jobs leave with it through unregisterAll.
class AKASHI_CORE_EXPORT Scheduler : public QObject, public Service, public OwnedRegistry
{
    Q_OBJECT

  public:
    explicit Scheduler(QObject *parent = nullptr);

    QString serviceId() const override;
    ServiceVersion serviceVersion() const override;

    // Registers a job under an id, replacing a job with the same id. The
    // postpone check may delay a due run; it is retried half an hour
    // later. Returns false when the id, schedule or action is unusable.
    bool schedule(const QString &f_id, const Schedule &f_schedule, std::function<void()> f_action,
                  const QString &f_owner_id = {}, const std::function<bool()> &f_postpone = {});

    void cancel(const QString &f_id);
    void unregisterAll(const QString &f_owner_id) override;

    // When the job next fires; empty for an unknown id.
    std::optional<QDateTime> nextRunAt(const QString &f_id) const;

    // Runs the job immediately. A repeating job keeps its rhythm; a
    // one-shot is spent by running.
    bool runNow(const QString &f_id);

  private:
    struct Job
    {
        QString id;
        Schedule schedule;
        std::function<void()> action;
        QString owner_id;
        std::function<bool()> postpone;
        QDateTime next_due;
    };

    void onTick();
    void rearm();

    QList<Job> m_jobs;
    QTimer *m_timer = nullptr;
};

} // namespace akashi
