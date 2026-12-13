#pragma once

#include "akashi/log_entry.h"
#include "akashi/log_writer.h"
#include "akashi/library_export.h"
#include "shared/owned_registry.h"

#include <QHash>
#include <QList>
#include <QMutex>
#include <QObject>
#include <QString>
#include <QWaitCondition>

#include <memory>

class QThread;

namespace akashi {

// Takes entries, remembers the latest of every group, and hands them to the
// writers on a thread of its own, so a slow disk never holds up the program.
// Unless a function says otherwise it belongs to the thread the log lives in.
class AKASHI_LIBRARY_EXPORT Log : public QObject, public OwnedRegistry
{
    Q_OBJECT

  public:
    // f_remembered is how many entries of each group stay in memory.
    explicit Log(int f_remembered = 500, QObject *parent = nullptr);

    // Writes what is still waiting.
    ~Log() override;

    void add(LogEntry f_entry);

    // The latest entries of a group, oldest first; all of them for 0.
    QList<LogEntry> recent(const QString &f_group, int f_count = 0) const;

    // The entry as one line, through the template of its type: {timestamp} and
    // {name} for each of its values. A name the entry does not have stays as
    // it is. A line break in a value is written as \n, so nobody can make up
    // a line. Empty when the type has no template. From any thread.
    QString format(const LogEntry &f_entry) const;

    virtual void setTemplate(const QString &f_type, const QString &f_template, const QString &f_owner_id = {});
    bool hasTemplate(const QString &f_type) const;

    // False when there is a writer with this id already.
    bool addWriter(std::shared_ptr<LogWriter> f_writer, const QString &f_owner_id = {});

    // Removes the owner's writers and waits until they are gone: the code of a
    // plugin may leave right after. Give up your own pointer to them before.
    void removeWriters(const QString &f_owner_id);

    // Removes the owner's writers and templates.
    void unregisterAll(const QString &f_owner_id) override;

    // Asks every writer to tidy up, on the log's thread.
    void runMaintenance();

  protected:
    // The writers of an owner, without keeping them alive.
    QList<std::weak_ptr<LogWriter>> writersOf(const QString &f_owner_id) const;

  private:
    struct WriterEntry
    {
        std::shared_ptr<LogWriter> writer;
        QString owner_id;
    };

    struct Template
    {
        QString text;
        QString owner_id;
    };

    void work();

    int m_remembered;
    QHash<QString, QList<LogEntry>> m_recent;

    // Everything below is shared with the log's thread.
    mutable QMutex m_mutex;
    QWaitCondition m_work;
    QWaitCondition m_removed;
    QHash<QString, Template> m_templates;
    QList<LogEntry> m_waiting;
    QList<WriterEntry> m_writers;
    // Writers are destroyed on the log's thread, because one may hold things
    // that belong to it, such as a database connection.
    QList<std::shared_ptr<LogWriter>> m_retired;
    bool m_retiring = false;
    bool m_maintenance = false;
    bool m_stop = false;

    QThread *m_thread = nullptr;
};

} // namespace akashi
