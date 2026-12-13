#pragma once

#include "akashi/moderation.h"
#include "akashi_core_export.h"

class DbManager;
class ServerContext;

namespace akashi {

// Backs the akashi.moderation service with the server's own database and
// its sanction, kick and ban machinery. Owned by ServerContext; the tests
// construct one over an in-memory database with no server behind it, in
// which case the write verbs refuse with a warning.
class AKASHI_CORE_EXPORT CoreModerationService : public ModerationService
{
  public:
    CoreModerationService(DbManager *f_db, ServerContext *f_server);

    QList<BanHistoryEntry> banHistory(const QString &f_ipid) const override;
    QList<BanHistoryEntry> banHistoryByHwid(const QString &f_hwid) const override;
    QList<SanctionEntry> activeSanctions(const QString &f_ipid) const override;
    void applyTimedSanction(const QString &f_ipid, const QString &f_sanction_id, const QDateTime &f_until, const QString &f_issuer) override;
    void liftSanction(const QString &f_ipid, const QString &f_sanction_id) override;
    int kick(const QString &f_ipid, const QString &f_reason, const QString &f_issuer) override;
    int ban(const QString &f_ipid, qint64 f_duration_seconds, const QString &f_reason, const QString &f_issuer) override;

  private:
    DbManager *m_db;
    ServerContext *m_server;
};

} // namespace akashi
