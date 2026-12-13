#include "core/account_store.h"

#include "shared/crypto_helper.h"

namespace akashi {

static const int SALT_LENGTH = 16;

static bool hasChanged(const std::optional<DatabaseChange> &f_change) { return f_change && f_change->rows > 0; }

AccountStore::AccountStore(const Database &f_database) :
    m_database(f_database)
{}

bool AccountStore::create(const QString &f_name, const QString &f_password, const QString &f_role) const
{
    // Nothing may be added when the check itself failed, or the account could
    // be there twice.
    const auto l_rows = m_database.read(QStringLiteral("SELECT ID FROM users WHERE USERNAME = ?"), {f_name});
    if (!l_rows || !l_rows->isEmpty()) {
        return false;
    }
    const QByteArray l_salt = CryptoHelper::randbytes(SALT_LENGTH);
    return hasChanged(m_database.change(QStringLiteral("INSERT INTO users(USERNAME, SALT, PASSWORD, ACL) VALUES(?, ?, ?, ?)"),
                                        {f_name, QString::fromLatin1(l_salt.toHex()), CryptoHelper::hash_password(l_salt, f_password), f_role}));
}

bool AccountStore::remove(const QString &f_name) const
{
    return f_name != QStringLiteral("root") && hasChanged(m_database.change(QStringLiteral("DELETE FROM users WHERE USERNAME = ?"), {f_name}));
}

bool AccountStore::setRole(const QString &f_name, const QString &f_role) const
{
    return hasChanged(m_database.change(QStringLiteral("UPDATE users SET ACL = ? WHERE USERNAME = ?"), {f_role, f_name}));
}

bool AccountStore::setPassword(const QString &f_name, const QString &f_password) const
{
    const QByteArray l_salt = CryptoHelper::randbytes(SALT_LENGTH);
    return hasChanged(m_database.change(QStringLiteral("UPDATE users SET PASSWORD = ?, SALT = ? WHERE USERNAME = ?"),
                                        {CryptoHelper::hash_password(l_salt, f_password), QString::fromLatin1(l_salt.toHex()), f_name}));
}

std::optional<AccountStore::Credentials> AccountStore::find(const QString &f_name) const
{
    const auto l_rows = m_database.read(QStringLiteral("SELECT SALT, PASSWORD, ACL FROM users WHERE USERNAME = ?"), {f_name});
    if (!l_rows || l_rows->isEmpty()) {
        return std::nullopt;
    }
    const DatabaseRow &l_row = l_rows->constFirst();
    return Credentials{l_row.value(0).toString(), l_row.value(1).toString(), l_row.value(2).toString()};
}

QString AccountStore::role(const QString &f_name) const
{
    const std::optional<Credentials> l_account = find(f_name);
    return l_account ? l_account->role : QString();
}

QStringList AccountStore::names() const
{
    QStringList l_names;
    for (const DatabaseRow &l_row : m_database.read(QStringLiteral("SELECT USERNAME FROM users ORDER BY ID")).value_or(QList<DatabaseRow>())) {
        l_names.append(l_row.value(0).toString());
    }
    return l_names;
}

} // namespace akashi
