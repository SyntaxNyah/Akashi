#pragma once

#include "akashi/log_writer_plugin.h"

// Writes the server log to the plugin's own database while the server's
// logging setting is "sql".
class SqlLoggerPlugin : public QObject, public akashi::LogWriterPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID AkashiLogWriterPlugin_iid FILE "plugin.json")
    Q_INTERFACES(akashi::LogWriterPlugin)

  public:
    QString loggingMode() const override;
    std::unique_ptr<akashi::LogWriter> createLogWriter(akashi::ServerPluginContext &f_context) override;
};
