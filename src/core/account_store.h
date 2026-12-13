#pragma once

#include "akashi/database.h"
#include "akashi_core_export.h"

#include <QString>
#include <QStringList>

#include <optional>

namespace akashi {

// The accounts of moderators in the server's database, each with a role from
// permissions.json.
class AKASHI_CORE_EXPORT AccountStore
{
  public:
    explicit AccountStore(const Database &f_database);

    struct Credentials
    {
        QString salt;
        QString hash;
        QString role;
    };

    // False when there is one already or it could not be stored.
    bool create(const QString &f_name, const QString &f_password, const QString &f_role) const;
    // These are false when there is no such account. The account "root" cannot
    // be removed, so nobody locks themselves out.
    bool remove(const QString &f_name) const;
    bool setRole(const QString &f_name, const QString &f_role) const;
    bool setPassword(const QString &f_name, const QString &f_password) const;

    std::optional<Credentials> find(const QString &f_name) const;
    // Empty when there is no such account.
    QString role(const QString &f_name) const;
    QStringList names() const;

  private:
    Database m_database;
};

} // namespace akashi
