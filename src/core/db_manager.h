#pragma once

#define DB_VERSION 6

#include "akashi_core_export.h"
#include "shared/crypto_helper.h"

#include <QDateTime>
#include <QFileInfo>
#include <QHostAddress>
#include <QSqlDatabase>
#include <QSqlDriver>
#include <QSqlError>
#include <QSqlQuery>

#include <optional>

/**
 * @brief A class used to handle database interaction.
 *
 * @details This class offers a layer above the QSqlDatabase class to manage semi-critical data.
 * Contrast with Logger, which dumbs its data into simple `.log` files.
 *
 * The DbManager handles user data, keeping track of only 'special' persons who are handled
 * differently than the average user.
 * This comes in two forms, when the user's client is banned, and when the user is a moderator.
 */
class AKASHI_CORE_EXPORT DbManager : public QObject
{
    Q_OBJECT

  public:
    /**
     * @brief Constructor for the DbManager class.
     *
     * @details Creates a database file at `config/akashi.db`, and creates two tables in it:
     * one for banned clients, and one for authorised users / moderators.
     */
    explicit DbManager(QSqlDatabase f_database);

    /**
     * @brief Destructor for the DbManager class. Closes the underlying database.
     */
    ~DbManager();

    /**
     * @brief Details about a ban.
     */
    struct BanInfo
    {
        QString ipid;       //!< The banned user's IPID.
        QHostAddress ip;    //!< The banned user's IP.
        QString hdid;       //!< The banned user's hardware ID.
        unsigned long time; //!< The time the ban was registered.
        QString reason;     //!< The reason given for the ban by the moderator who registered it.
        long long duration; //!< The duration of the ban, in seconds.
        int id;             //!< The unique ID of the ban.
        QString moderator;  //!< The moderator who issued the ban.
        QString full_ipid;  //!< The whole IPID, empty when nobody knows it.

        static constexpr long long PERMANENT = -2; //!< The duration of a ban without an end.

        bool isPermanent() const;
        QDateTime issued() const;
        QDateTime until() const; //!< Only for a ban that ends.

        /**
         * @brief The end of the ban as text, or f_permanent when it has none.
         */
        QString untilText(const QString &f_permanent, const QString &f_format = QStringLiteral("MM/dd/yyyy, hh:mm")) const;
    };

    /**
     * @brief A stored sanction: applied on connect while active. A timed
     * one is lifted by the scheduler; an untimed one holds until a
     * moderator lifts it by hand.
     */
    struct SanctionInfo
    {
        QString ipid;      //!< The sanctioned user's IPID.
        QString sanction;  //!< The sanction id, for example "muted".
        QString moderator; //!< The moderator who issued the sanction.
        qint64 issued;     //!< When the sanction was issued, in epoch seconds.
        qint64 expires;    //!< When the sanction lifts, in epoch seconds; -1 holds until lifted by hand.
        QString hwid;      //!< The sanctioned user's HWID, so a new IP does not shake the sanction off. May be empty.
        QString data;      //!< Sanction-specific payload, for example the charcurse character list.
        QString full_ipid; //!< The whole IPID, empty when nobody knows it.
    };

    /**
     * @brief False when the database could not be brought to the version
     * this server needs. The log says which step failed.
     */
    bool isReady() const { return m_ready; }

    /**
     * @brief Stores a sanction, replacing an earlier one for the same
     * IPID and sanction id.
     */
    void upsertSanction(const SanctionInfo &f_sanction);

    /**
     * @brief Removes a stored sanction.
     */
    void removeSanction(const QString &f_ipid, const QString &f_sanction);

    /**
     * @brief The sanctions still in force for an IPID at the given moment.
     */
    QList<SanctionInfo> sanctionsFor(const QString &f_ipid, qint64 f_now);

    /**
     * @brief The sanctions still in force for a person known by IPID or
     * HWID - the join-time check, so neither identifier shakes one off.
     */
    QList<SanctionInfo> sanctionsForIdentity(const QString &f_ipid, const QString &f_hwid, qint64 f_now);

    /**
     * @brief The stored row for one sanction, if any.
     */
    std::optional<SanctionInfo> sanctionRow(const QString &f_ipid, const QString &f_sanction);

    /**
     * @brief Every stored sanction, expired ones included - the boot pass
     * arms a lift for each and overdue lifts clean themselves up.
     */
    QList<SanctionInfo> allSanctions();

    // Whether a ban or a sanction has this hardware id.
    bool knowsHwid(const QString &f_hwid);

    /**
     * @brief Checks if there is a record in the Bans table with the given IPID.
     *
     * @param ipid The IPID to check if it is banned.
     *
     * @return A pair of values:
     * * First, a `bool` that is true if the query could return at least one such record.
     * * Then, a `QString` that is the reason for the ban.
     */
    std::pair<bool, BanInfo> isIPBanned(QString ipid);

    /**
     * @brief Checks if there is a record in the Bans table with the given hardware ID.
     *
     * @param hdid The hardware ID to check if it is banned.
     *
     * @return A pair of values:
     * * First, a `bool` that is true if the query could return at least one such record.
     * * Then, a `QString` that is the reason for the ban.
     */
    std::pair<bool, BanInfo> isHDIDBanned(QString hdid);

    // The IPID of the person at this address, made from addressOwner(), so it is
    // the same through a tunnel. The database keeps all of it, but people only
    // see and type the end. It is made with a random key in the database:
    // without that nobody can try which address an IPID belongs to.
    QString fullIpidOf(const QHostAddress &f_address) const;
    static QString shortIpid(const QString &f_ipid) { return f_ipid.right(IPID_LENGTH); }
    static constexpr int IPID_LENGTH = 8;

    // A ban of somebody with several computers has one entry for each. These
    // are all of the one that f_id belongs to, empty when there is none.
    QList<int> entriesOfBan(int f_id);

    /**
     * @brief Gets the last five bans made on the server.
     *
     * @return See brief description.
     */
    QList<BanInfo> recentBans();

    /**
     * @brief Registers a ban into the database.
     *
     * @param ban The details of the ban.
     *
     * @return The ID of the ban, or nothing when it could not be stored.
     */
    std::optional<int> addBan(BanInfo ban);

    /**
     * @brief Sets the duration of a given ban to 0, with all of its entries.
     *
     * @param id The ID of the ban to invalidate.
     *
     * @return False if no such ban exists, true if the invalidation was successful.
     */
    bool invalidateBan(int id);

    /**
     * @brief Creates an authorised user.
     *
     * @param username The username clients can use to log in with.
     * @param salt The salt to obfuscate the password with.
     * @param password The user's password.
     * @param acl The ACL role identifier.
     *
     * @return False if the user already exists, true if the user was successfully created.
     *
     * @see akashi::ClientSession#cmdLogin and akashi::ClientSession#cmdLogout for the username and password's contexts.
     * @see AclRolesHandler for details regarding ACL roles and ACL role identifiers.
     */
    bool createUser(QString username, QByteArray salt, QString password, QString acl);

    /**
     * @brief Deletes an authorised user from the database.
     *
     * @param username The username whose associated user to delete.
     *
     * @return False if the user didn't even exist, true if the user was successfully deleted.
     */
    bool deleteUser(QString username);

    /**
     * @brief Gets the ACL role of a given user.
     *
     * @param username The authorised user's name.
     *
     * @return The name identifier of a ACL role.
     *
     * @see AclRolesHandler for details about ACL roles.
     */
    QString acl(QString f_username);

    /**
     * @brief Authenticates a given user.
     *
     * @param username The username of the user trying to log in.
     * @param password The password of the user.
     *
     * @return True if the salted version of the inputted password matches the one stored in the user's record,
     * false if the user does not exist in the records, of if the passwords don't match.
     */
    bool authenticate(QString username, QString password);

    struct Credentials
    {
        QString salt;
        QString stored_hash;
        QString acl_role;
    };

    std::optional<Credentials> fetchCredentials(const QString &f_username);

    /**
     * @brief Updates the ACL role identifier of a given user.
     *
     * @details This function **DOES NOT** modify the ACL role itself. It is simply an identifier that determines which ACL role the user is linked to.
     *
     * @param username The username of the user to be updated.
     *
     * @param acl The ACL role identifier.
     *
     * @return True if the modification was successful, false if the user does not exist in the records.
     */
    bool updateACL(QString username, QString acl);

    /**
     * @brief Returns a list of the recorded users' usernames, ordered by ID.
     *
     * @return See brief description.
     */
    QStringList users();

    /**
     * @brief Gets information on a ban.
     *
     * @param lookup_type The type of ID to search
     *
     * @param id A Ban ID, IPID, or HDID to search for
     */
    QList<BanInfo> banInfo(QString lookup_type, QString id);

    /**
     * @brief Updates a ban.
     *
     * @param ban_id The ID of the ban to update.
     *
     * @param field The field to update, either "reason" or "duration".
     *
     * @param updated_info The info to update the field to.
     *
     * @return True if the modification was successful; false also when there is no such ban.
     */
    bool updateBan(int ban_id, QString field, QVariant updated_info);

    /**
     * @brief Updates the password of the given user.
     *
     * @param username The username to change.
     *
     * @param password The new password to change to.
     *
     * @return True if the password change was successful; false also when there is no such user.
     */
    bool updatePassword(QString username, QString password);

  private:
    /**
     * @brief Shared body of isIPBanned/isHDIDBanned: looks up active bans by a
     * single indexed column, applying the same fail-closed and expiry rules.
     * @param f_column The ban column to match on (a fixed literal, never input).
     * @param f_value The value to match against that column.
     * @param f_what The lowercase label for the fail-closed warning (ipid/hdid).
     */
    std::pair<bool, BanInfo> queryBan(const QString &f_condition, const QStringList &f_values, const char *f_what);

    /**
     * @brief The stand-in ban returned when a ban lookup itself fails, so the
     * connection check fails closed instead of admitting the client.
     */
    static BanInfo databaseErrorBan();

    /**
     * @brief The backing database that stores user details.
     */
    QSqlDatabase db;

    /**
     * @brief The current server DB version.
     */
    int db_version;

    bool m_ready = true;

    QByteArray m_ipid_key;
    // Reads the key. When there is none this makes one, and gives every ban
    // with a stored address its new IPID.
    bool loadIpidKey();
    bool convertBans(QSqlDatabase &f_db) const;
    // Copies the database before it changes for good.
    bool copyBeforeUpdate() const;

    /**
     * @brief checkVersion Checks the current server DB version.
     *
     * @return Returns the server DB version.
     */
    int checkVersion();

    /**
     * @brief updateDB Updates the server DB to the latest version.
     *
     * @param current_version The current DB version.
     *
     * @return False when a step failed. The steps after it are not run then,
     * and the database stays at the version it reached.
     */
    bool updateDB(int current_version);
};
