#pragma once

#include "akashi/database.h"
#include "akashi_core_export.h"
#include "core/account_store.h"
#include "core/ban_store.h"
#include "core/sanction_store.h"

#include <QByteArray>
#include <QHostAddress>
#include <QString>

namespace akashi {

// What the server itself keeps in its database. This makes the tables and
// brings old ones up to date; each store has the SQL for its own table.
class AKASHI_CORE_EXPORT ServerDatabase
{
  public:
    // The version of the tables this server works with.
    static constexpr int VERSION = 6;

    explicit ServerDatabase(const Database &f_database);

    // False when the database could not be brought to the version this server
    // needs. The log says which step failed.
    bool isReady() const { return m_is_ready; }

    // The whole IPID of the person at this address. It is made with a random
    // key in the database.
    QString fullIpidOf(const QHostAddress &f_address) const;

    const BanStore bans;
    const SanctionStore sanctions;
    const AccountStore accounts;

  private:
    // Those that are missing.
    bool makeTables() const;
    bool updateTables() const;
    // Reads the key. When there is none this makes one, and gives every ban
    // with a stored address its new IPID.
    bool loadIpidKey();
    bool convertBans() const;

    Database m_database;
    QByteArray m_ipid_key;
    bool m_is_ready = false;
};

} // namespace akashi
