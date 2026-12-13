#pragma once

#include "akashi/moderation.h"
#include "akashi_core_export.h"

#include <QDateTime>
#include <QHostAddress>
#include <QList>
#include <QMetaType>
#include <QString>

#include <functional>
#include <optional>

namespace akashi {

class CharacterList;
class ClientSession;
class Log;
class PlayerDirectory;
class RuleRegistry;
class Scheduler;
class ServerDatabase;
class ServiceRegistry;

// Somebody a moderator means, who need not be here any more.
struct Person
{
    QString ipid;      // empty when only the hardware id was typed
    QString full_ipid; // empty when only the IPID was typed
    QString hwid;      // empty when only the IPID is known, like the address
    QHostAddress address;
    QString name;       // for the answer to the moderator
    int client_id = -1; // the ID when a player was named by it
    bool was_seen = false;
};

struct LeftPerson
{
    int number = 0;
    Person person;
    int client_id = -1; // the ID that they had
    QDateTime left_at;
};

// Kicks, bans and sanctions: what is stored, what it does to the people who
// are online, the log entry and the event. Whether somebody may do it is the
// caller's question. Plugins get the ModerationService part of it.
class AKASHI_CORE_EXPORT CoreModerationService : public ModerationService
{
  public:
    CoreModerationService(const ServerDatabase &f_database, PlayerDirectory &f_players, const CharacterList &f_characters, Scheduler &f_scheduler,
                          Log &f_log, RuleRegistry &f_rules, ServiceRegistry *f_services);

    QList<BanHistoryEntry> banHistory(const QString &f_ipid) const override;
    QList<BanHistoryEntry> banHistoryByHwid(const QString &f_hwid) const override;
    QList<SanctionEntry> activeSanctions(const QString &f_ipid) const override;
    void applyTimedSanction(const QString &f_ipid, const QString &f_sanction_id, const QDateTime &f_until, const QString &f_issuer) override;
    void liftSanction(const QString &f_ipid, const QString &f_sanction_id) override;
    int kick(const QString &f_ipid, const QString &f_reason, const QString &f_issuer) override;
    int ban(const QString &f_ipid, qint64 f_duration_seconds, const QString &f_reason, const QString &f_issuer) override;

    // Reads how a moderator names somebody: the ID of a player, "L3" for
    // number 3 in the list of those who left, an IPID or a hardware id. f_error
    // says what is wrong when there is no answer.
    std::optional<Person> findPerson(const QString &f_text, QString &f_error) const;
    // Keeps the last 50 in memory, so that they can be banned afterwards.
    void rememberLeft(const ClientSession &f_client);
    // Those who left first come first.
    const QList<LeftPerson> &leftPeople() const { return m_left; }

    // Kicks only these clients.
    void kickClients(const QList<ClientSession *> &f_targets, const QString &f_target_ipid, const QString &f_reason, const QString &f_moderator);

    struct BanResult
    {
        int ban_id = -1; // the first one, all of them end together
        int clients_kicked = 0;
        // False when a ban could not be stored, so the person can come back.
        bool saved = true;
    };
    // Stores one ban for every hardware id behind the address, and for
    // everybody who uses the computer of that person. -2 seconds is forever, which f_perma_text spells out. f_notice makes the text the
    // banned people see, without it they see the reason.
    BanResult banPlayers(const Person &f_person, long long f_duration_secs, const QString &f_reason, const QString &f_moderator, const QString &f_perma_text,
                         const std::function<QString(int f_ban_id, const QString &f_until)> &f_notice = {});

    // Stores a sanction and puts it on every client of that person. Without
    // f_until it holds until somebody lifts it. f_data belongs to the
    // sanction, like the characters of a charcurse. f_exempt is left alone: a
    // moderator can share the address of the target. Returns who got it.
    QList<ClientSession *> applySanction(const QString &f_ipid, const QString &f_hwid, const QString &f_sanction, const QString &f_moderator,
                                         const std::optional<QDateTime> &f_until, const QString &f_data = {}, ClientSession *f_exempt = nullptr);
    // Takes it away again, stored or not. Returns who had it lifted.
    QList<ClientSession *> removeSanction(const QString &f_ipid, const QString &f_sanction, const QString &f_hwid = {});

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

    // The one that was here last with this IPID.
    Person personWithIpid(const QString &f_ipid) const;
    std::optional<Person> personWithHwid(const QString &f_hwid) const;

    QList<LeftPerson> m_left;
    int m_last_left_number = 0;

    const ServerDatabase &m_database;
    PlayerDirectory &m_players;
    const CharacterList &m_characters;
    Scheduler &m_scheduler;
    Log &m_log;
    RuleRegistry &m_rules;
    ServiceRegistry *m_services;
};

} // namespace akashi

Q_DECLARE_METATYPE(akashi::Person)
