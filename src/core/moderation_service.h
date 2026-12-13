#pragma once

#include "akashi/moderation.h"
#include "akashi_core_export.h"

#include <QDateTime>
#include <QList>
#include <QString>

#include <functional>
#include <optional>

class DbManager;

namespace akashi {

class CharacterList;
class ClientSession;
class Log;
class PlayerDirectory;
class RuleRegistry;
class Scheduler;
class ServiceRegistry;

// Kicks, bans and sanctions: what is stored, what it does to the people who
// are online, the log entry and the event. Whether somebody may do it is the
// caller's question. Plugins get the ModerationService part of it.
class AKASHI_CORE_EXPORT CoreModerationService : public ModerationService
{
  public:
    CoreModerationService(DbManager &f_db, PlayerDirectory &f_players, const CharacterList &f_characters, Scheduler &f_scheduler,
                          Log &f_log, RuleRegistry &f_rules, ServiceRegistry *f_services);

    QList<BanHistoryEntry> banHistory(const QString &f_ipid) const override;
    QList<BanHistoryEntry> banHistoryByHwid(const QString &f_hwid) const override;
    QList<SanctionEntry> activeSanctions(const QString &f_ipid) const override;
    void applyTimedSanction(const QString &f_ipid, const QString &f_sanction_id, const QDateTime &f_until, const QString &f_issuer) override;
    void liftSanction(const QString &f_ipid, const QString &f_sanction_id) override;
    int kick(const QString &f_ipid, const QString &f_reason, const QString &f_issuer) override;
    int ban(const QString &f_ipid, qint64 f_duration_seconds, const QString &f_reason, const QString &f_issuer) override;

    // Kicks only these clients.
    void kickClients(const QList<ClientSession *> &f_targets, const QString &f_target_ipid, const QString &f_reason, const QString &f_moderator);

    struct BanResult
    {
        int ban_id = -1;
        int clients_kicked = 0;
        // False when a ban could not be stored, so the person can come back.
        bool saved = true;
    };
    // Stores one ban for every hardware id behind the address. -2 seconds is
    // forever, which f_perma_text spells out. f_notice makes the text the
    // banned people see, without it they see the reason.
    BanResult banPlayers(const QString &f_ipid, long long f_duration_secs, const QString &f_reason, const QString &f_moderator, const QString &f_perma_text,
                         const std::function<QString(int f_ban_id, const QString &f_until)> &f_notice = {});

    // Stores a sanction and puts it on every client of that person. Without
    // f_until it holds until somebody lifts it. f_data belongs to the
    // sanction, like the characters of a charcurse. f_exempt is left alone: a
    // moderator can share the address of the target. Returns who got it.
    QList<ClientSession *> applySanction(const QString &f_ipid, const QString &f_hwid, const QString &f_sanction, const QString &f_moderator,
                                         const std::optional<QDateTime> &f_until, const QString &f_data = {}, ClientSession *f_exempt = nullptr);
    // Takes it away again, stored or not. Returns who had it lifted.
    QList<ClientSession *> removeSanction(const QString &f_ipid, const QString &f_sanction);

    // Puts the stored sanctions of somebody who connects on them.
    void applyStoredSanctions(ClientSession *f_client);
    // Schedules the end of every stored sanction that has one. Those that
    // are over end right away.
    void armStoredSanctions();

  private:
    void scheduleSanctionLift(const QString &f_ipid, const QString &f_sanction, const QDateTime &f_until);
    void onSanctionExpired(const QString &f_ipid, const QString &f_sanction);
    void applySanctionToSession(ClientSession *f_client, const QString &f_sanction, const QString &f_data);
    void clearSanctionOnSession(ClientSession *f_client, const QString &f_sanction);

    DbManager &m_db;
    PlayerDirectory &m_players;
    const CharacterList &m_characters;
    Scheduler &m_scheduler;
    Log &m_log;
    RuleRegistry &m_rules;
    ServiceRegistry *m_services;
};

} // namespace akashi
