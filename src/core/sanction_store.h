#pragma once

#include "akashi/database.h"
#include "akashi_core_export.h"

#include <QList>
#include <QString>

#include <optional>

namespace akashi {

// A stored punishment, like a mute.
struct SanctionInfo
{
    QString ipid;        // the end of the IPID
    QString sanction;    // like "muted"
    QString moderator;   //
    qint64 issued = 0;   // in epoch seconds
    qint64 expires = -1; // in epoch seconds, -1 until somebody lifts it
    QString hwid;        // so a new address does not shake it off; may be empty
    QString data;        // what belongs to it, like the characters of a charcurse
    QString full_ipid;   // empty when nobody knows the whole IPID
};

// The punishments in the server's database.
class AKASHI_CORE_EXPORT SanctionStore
{
  public:
    explicit SanctionStore(const Database &f_database);

    // Stores one, in the place of an earlier one of the same kind.
    void set(const SanctionInfo &f_sanction) const;
    void remove(const QString &f_ipid, const QString &f_sanction) const;

    // Those that hold somebody at f_now, by their IPID or hardware id.
    QList<SanctionInfo> activeFor(const QString &f_ipid, const QString &f_hwid, qint64 f_now) const;
    std::optional<SanctionInfo> find(const QString &f_ipid, const QString &f_sanction) const;
    // Also those that have run out.
    QList<SanctionInfo> all() const;
    bool knowsHwid(const QString &f_hwid) const;

  private:
    Database m_database;
};

} // namespace akashi
