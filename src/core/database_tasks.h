#pragma once

#include <QObject>

namespace akashi {

class ConsoleMenu;
class DatabaseService;
class PlayerDirectory;
class Scheduler;
class ServerDatabase;

} // namespace akashi

class ServerSettings;

namespace akashi {

// Looks after the databases: maintenance and backups at the times from the
// config, and the tasks about databases in the console.
class DatabaseTasks : public QObject
{
  public:
    DatabaseTasks(DatabaseService &f_service, const ServerDatabase &f_database, Scheduler &f_scheduler, const ServerSettings &f_settings,
                  const PlayerDirectory &f_players, QObject *f_parent = nullptr);

    void schedule();
    void addTo(ConsoleMenu &f_console);

  private:
    void maintain();
    void maintainAndReport();
    void backUpAndReport();
    void showBans() const;
    void showSanctions() const;
    void showOverview() const;

    DatabaseService &m_service;
    const ServerDatabase &m_database;
    Scheduler &m_scheduler;
    const ServerSettings &m_settings;
    const PlayerDirectory &m_players;
};

} // namespace akashi
