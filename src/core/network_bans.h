#pragma once

#include "core/mmdb_reader.h"

#include <QHostAddress>
#include <QList>
#include <QString>

#include <utility>

namespace akashi {

// The networks that ipbans.json keeps out: ranges of addresses, and everything
// that a banned provider owns.
class NetworkBans
{
  public:
    void load(const QString &f_path);
    bool contains(const QHostAddress &f_address);

  private:
    // Read once, because every connection is checked.
    QList<std::pair<QHostAddress, int>> m_ranges;
    // The numbers of the providers, and the database that knows whose an address is.
    QList<quint32> m_providers;
    MmdbReader m_provider_database;
};

} // namespace akashi
