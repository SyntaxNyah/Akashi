#pragma once

#include "akashi/database.h"
#include "akashi_core_export.h"

#include <QDateTime>
#include <QHostAddress>
#include <QList>
#include <QString>

#include <optional>

namespace akashi {

// One entry in the ban list.
struct AKASHI_CORE_EXPORT BanInfo
{
    QString ipid;        // the end of the IPID
    QHostAddress ip;     //
    QString hdid;        // the hardware id
    qint64 time = 0;     // when it was given, in epoch seconds
    QString reason;      //
    qint64 duration = 0; // in seconds
    int id = 0;          //
    QString moderator;   //
    QString full_ipid;   // empty when nobody knows the whole IPID

    static constexpr qint64 PERMANENT = -2; // the duration of a ban without an end

    bool isPermanent() const;
    bool isActive() const;
    QDateTime issued() const;
    QDateTime until() const; // only for a ban that ends
    // The end of the ban as text, or f_permanent when it has none.
    QString untilText(const QString &f_permanent, const QString &f_format = QStringLiteral("MM/dd/yyyy, hh:mm")) const;
};

// The bans in the server's database. A ban of somebody with several computers
// has one entry for each, and they change and end together.
class AKASHI_CORE_EXPORT BanStore
{
  public:
    explicit BanStore(const Database &f_database);

    // The ban that keeps somebody out, if there is one. When the list cannot
    // be read that is a ban too: otherwise a broken database would let every
    // banned player back in.
    std::optional<BanInfo> activeByIpid(const QString &f_ipid) const;
    std::optional<BanInfo> activeByHwid(const QString &f_hwid) const;

    // Ended bans too, the newest first.
    QList<BanInfo> byIpid(const QString &f_ipid) const;
    QList<BanInfo> byHwid(const QString &f_hwid) const;
    std::optional<BanInfo> byId(int f_id) const;
    // The last five, the newest last.
    QList<BanInfo> recent() const;
    // Nothing when they could not be read.
    std::optional<QList<BanInfo>> all() const;

    // The ids of every entry of the ban that f_id belongs to, empty when there
    // is none.
    QList<int> entriesOf(int f_id) const;

    // The id of the new ban, or nothing when it could not be stored.
    std::optional<int> add(const BanInfo &f_ban) const;
    // These change every entry of the ban. False when there is none or a
    // change failed.
    bool end(int f_id) const;
    bool setReason(int f_id, const QString &f_reason) const;
    bool setDuration(int f_id, qint64 f_seconds) const;

  private:
    std::optional<BanInfo> activeWhere(const QString &f_condition, const QVariantList &f_values) const;
    QList<BanInfo> find(const QString &f_condition, const QVariantList &f_values) const;
    bool changeEntries(int f_id, const QString &f_column, const QVariant &f_value) const;

    Database m_database;
};

} // namespace akashi
