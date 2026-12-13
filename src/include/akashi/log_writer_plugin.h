#pragma once

#include "akashi/log_writer.h"
#include "akashi/server_plugin_context.h"
#include "akashi/sdk_version.h"

#include <QObject>
#include <QString>
#include <QtPlugin>

#include <memory>

namespace akashi {

// A plugin that writes the server log somewhere. The server's LogService
// asks it for a LogWriter when the log needs one and is the only one
// holding it.
class LogWriterPlugin
{
  public:
    virtual ~LogWriterPlugin() = default;

    // The value of the server's logging setting this writer is for. The
    // writer exists only while the setting has that value. Empty means
    // always.
    virtual QString loggingMode() const { return {}; }

    // Called on the main thread, and again whenever the logging setting
    // comes back to this plugin's mode. The writer itself is used and
    // destroyed on the log thread. Null means no writer can be made.
    virtual std::unique_ptr<LogWriter> createLogWriter(ServerPluginContext &f_context) = 0;
};

} // namespace akashi

#define AkashiLogWriterPlugin_iid "org.akashi.LogWriterPlugin/" AKASHI_SDK_VERSION
Q_DECLARE_INTERFACE(akashi::LogWriterPlugin, AkashiLogWriterPlugin_iid)
