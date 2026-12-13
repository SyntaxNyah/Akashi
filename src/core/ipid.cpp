#include "core/ipid.h"

#include "shared/address.h"

#include <QCryptographicHash>
#include <QMessageAuthenticationCode>

namespace akashi {

QString fullIpid(const QHostAddress &f_address, const QByteArray &f_key)
{
    return QString::fromLatin1(QMessageAuthenticationCode::hash(addressOwner(f_address).toUtf8(), f_key, QCryptographicHash::Sha256).toHex().left(FULL_IPID_LENGTH));
}

QString shortIpid(const QString &f_ipid)
{
    return f_ipid.right(IPID_LENGTH);
}

QString storedIpid(const QString &f_short, const QString &f_full)
{
    // Not null, because the column does not take that.
    return f_full.isEmpty() ? QStringLiteral("") + f_short : f_full;
}

IpidCondition::IpidCondition(const QString &f_ipid) :
    // Bans by hardware id have no IPID, and are not all the same person.
    sql(f_ipid.size() == FULL_IPID_LENGTH ? QStringLiteral("IPID IN (?, ?)") : QStringLiteral("(IPID <> '' AND substr(IPID, -%1) IN (?, ?))").arg(IPID_LENGTH)),
    values{f_ipid, shortIpid(f_ipid)}
{}

} // namespace akashi
