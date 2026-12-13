#pragma once

#include "akashi_core_export.h"

#include <QHostAddress>
#include <QString>
#include <QVariantList>

namespace akashi {

// The IPID of a person is made from their address. The database keeps all of
// it, but people only see and type the end.
constexpr int FULL_IPID_LENGTH = 32;
constexpr int IPID_LENGTH = 8;

// The whole IPID of the person at this address, made from addressOwner(), so
// it is the same through a tunnel. Without the key nobody can try which
// address an IPID belongs to.
AKASHI_CORE_EXPORT QString fullIpid(const QHostAddress &f_address, const QByteArray &f_key);
AKASHI_CORE_EXPORT QString shortIpid(const QString &f_ipid);

// What goes into the IPID column: the whole one when it is known.
QString storedIpid(const QString &f_short, const QString &f_full);

// A condition that finds the rows of a person, and its values. A whole IPID
// does not match the whole one of somebody else with the same end. Where only
// the end was known it has to be enough.
struct IpidCondition
{
    explicit IpidCondition(const QString &f_ipid);

    QString sql;
    QVariantList values;
};

} // namespace akashi
