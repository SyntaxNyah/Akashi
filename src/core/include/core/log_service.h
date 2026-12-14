#pragma once

// Server internals: this can change with any server build. A plugin that
// includes it lists "internals" in its plugin.json and is rebuilt with every
// server.

#include "akashi/log_event.h"
#include "akashi/service.h"
#include "akashi_core_export.h"
#include "log/log.h"

#include <QString>

namespace akashi {

class ConfigStore;

// The server's log: a Log with the templates from text/logtext.
class AKASHI_CORE_EXPORT LogService : public Log, public Service
{
    Q_OBJECT

  public:
    explicit LogService(ConfigStore *f_config_store, int f_remembered = 500, QObject *parent = nullptr);

    QString serviceId() const override;
    ServiceVersion serviceVersion() const override;

    void log(const LogEvent &f_event) { add(f_event); }

    // Adds a template the way an operator may write it: with numbers like %1
    // from old config files, and with a warning about names the log does not
    // know.
    void setTemplate(const QString &f_type, const QString &f_template, const QString &f_owner_id = {}) override;

  public Q_SLOTS:
    void reloadTemplates();

  private:
    ConfigStore *m_config_store;
};

} // namespace akashi
