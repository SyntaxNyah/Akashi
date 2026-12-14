#include "core/database_tasks.h"

#include "core/console_menu.h"
#include "core/database_service.h"
#include "core/player_directory.h"
#include "core/scheduler.h"
#include "core/server_database.h"
#include "core/server_settings.h"

#include <QDateTime>
#include <QPointer>

#include <functional>

namespace akashi {

static const QString MAINTENANCE = QStringLiteral("database maintenance");
static const QString BACKUPS = QStringLiteral("database backups");

DatabaseTasks::DatabaseTasks(DatabaseService &f_service, const ServerDatabase &f_database, Scheduler &f_scheduler, const ServerSettings &f_settings,
                             const PlayerDirectory &f_players, QObject *f_parent) :
    QObject(f_parent),
    m_service(f_service),
    m_database(f_database),
    m_scheduler(f_scheduler),
    m_settings(f_settings),
    m_players(f_players)
{}

void DatabaseTasks::schedule()
{
    std::function<bool()> l_is_busy;
    const int l_max_players = m_settings.maintenance_max_players();
    if (l_max_players >= 0) {
        l_is_busy = [this, l_max_players] { return m_players.joinedCount() > l_max_players; };
    }
    m_scheduler.schedule(MAINTENANCE, Schedule::fromDayWord(m_settings.maintenance_day(), m_settings.maintenance_time()),
                         std::bind_front(&DatabaseTasks::maintain, this), {}, l_is_busy);
    m_scheduler.schedule(BACKUPS, Schedule::fromDayWord(m_settings.backup_day(), m_settings.backup_time()),
                         [this] { m_service.runBackups(m_settings.backup_keep()); });
}

void DatabaseTasks::addTo(ConsoleMenu &f_console)
{
    f_console.registerScheduledAction(MAINTENANCE, [this] { return m_scheduler.nextRunAt(MAINTENANCE); }, std::bind_front(&DatabaseTasks::maintainAndReport, this));
    f_console.registerScheduledAction(BACKUPS, [this] { return m_scheduler.nextRunAt(BACKUPS); }, std::bind_front(&DatabaseTasks::backUpAndReport, this));
    f_console.registerAction(QStringLiteral("show recent bans"), std::bind_front(&DatabaseTasks::showBans, this));
    f_console.registerAction(QStringLiteral("show stored sanctions"), std::bind_front(&DatabaseTasks::showSanctions, this));
    f_console.registerAction(QStringLiteral("show database overview"), std::bind_front(&DatabaseTasks::showOverview, this));
}

void DatabaseTasks::maintain() { m_service.runMaintenance(m_settings.maintenance_vacuum()); }

void DatabaseTasks::maintainAndReport()
{
    const QPointer<ConsoleMenu> l_console = ConsoleMenu::activeSession();
    if (l_console) {
        l_console->printOut(QStringLiteral("Maintenance has started."));
    }
    m_service.runMaintenance(m_settings.maintenance_vacuum()).then(this, [l_console] {
        if (l_console) {
            l_console->printOut(QStringLiteral("Maintenance finished; timings are in the server log."));
        }
    });
}

void DatabaseTasks::backUpAndReport()
{
    const QPointer<ConsoleMenu> l_console = ConsoleMenu::activeSession();
    if (l_console) {
        l_console->printOut(QStringLiteral("The backup has started."));
    }
    m_service.runBackups(m_settings.backup_keep()).then(this, [l_console](int f_written) {
        if (l_console) {
            l_console->printOut(QStringLiteral("Backed up %1 database(s).").arg(f_written));
        }
    });
}

void DatabaseTasks::showBans() const
{
    ConsoleMenu *l_console = ConsoleMenu::activeSession();
    if (!l_console) {
        return;
    }
    const QList<BanInfo> l_bans = m_database.bans.recent();
    if (l_bans.isEmpty()) {
        l_console->printOut(QStringLiteral("No bans on record."));
        return;
    }
    for (const BanInfo &l_ban : l_bans) {
        const QString l_format = QStringLiteral("yyyy-MM-dd hh:mm");
        l_console->printOut(QStringLiteral("#%1 | %2 | banned %3 | until %4 | by %5 | %6")
                                .arg(l_ban.id)
                                .arg(l_ban.ipid,
                                     l_ban.issued().toString(l_format),
                                     l_ban.untilText(QStringLiteral("permanent"), l_format), l_ban.moderator, l_ban.reason));
    }
}

void DatabaseTasks::showSanctions() const
{
    ConsoleMenu *l_console = ConsoleMenu::activeSession();
    if (!l_console) {
        return;
    }
    const QList<SanctionInfo> l_rows = m_database.sanctions.all();
    if (l_rows.isEmpty()) {
        l_console->printOut(QStringLiteral("No stored sanctions."));
        return;
    }
    for (const SanctionInfo &l_row : l_rows) {
        const QString l_until = l_row.expires < 0
                                    ? QStringLiteral("until lifted by hand")
                                    : QStringLiteral("until ") + QDateTime::fromSecsSinceEpoch(l_row.expires).toString(QStringLiteral("yyyy-MM-dd hh:mm"));
        QString l_line = QStringLiteral("%1 | %2 | by %3 | %4").arg(l_row.ipid, l_row.sanction, l_row.moderator, l_until);
        if (!l_row.data.isEmpty()) {
            l_line += QStringLiteral(" | ") + l_row.data;
        }
        l_console->printOut(l_line);
    }
    l_console->printOut(QStringLiteral("Lift one with /lift_sanction <ipid> <sanction> in game."));
}

void DatabaseTasks::showOverview() const
{
    if (ConsoleMenu *l_console = ConsoleMenu::activeSession()) {
        const QStringList l_lines = m_service.overview();
        for (const QString &l_line : l_lines) {
            l_console->printOut(l_line);
        }
    }
}

} // namespace akashi
