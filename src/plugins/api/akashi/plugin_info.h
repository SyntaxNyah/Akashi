#pragma once

#include "akashi/library_export.h"
#include "akashi/service.h"

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

namespace akashi {

// What a plugin declares about itself, in its plugin.json or in the header
// of a script, and how it is doing.
struct PluginInfo
{
    QString id;
    ServiceVersion version;

    // The credit line /about shows while the plugin runs.
    QString about;

    // The parts of the server the plugin works with; PluginContext lists
    // them. Everything else is refused.
    QStringList uses;

    // Other plugins that have to run first: their id, or something they
    // offer.
    QStringList needs;

    // What the plugin provides besides its own id: the services it shares
    // with other plugins, or "script-host.<runtime>" for a script host.
    QStringList offers;

    QString file_path;

    // Only for scripts: the language ("lua", "python") and the file its
    // host runs.
    QString runtime;
    QString entry_path;

    // How long the last start took, so operators can spot heavy plugins.
    qint64 boot_ms = 0;

    enum class State
    {
        Stopped,
        Started,
        Failed,
    };
    State state = State::Stopped;

    // Why the plugin is not running; empty unless it failed.
    QString error;

    bool isScript() const { return !runtime.isEmpty(); }
    bool provides(const QString &f_name) const { return id == f_name || offers.contains(f_name); }
};

// Reads the fields plugin.json and script headers share: id, version, about,
// uses, needs and offers. Fields nobody reads are named in the log.
AKASHI_LIBRARY_EXPORT PluginInfo readPluginFields(const QJsonObject &f_fields, const QString &f_file_path);

// Reads the header of a script plugin: the JSON object after the
// "akashi-plugin" marker near the top of the file. Every field has a
// default - the id is the file name, the version 1.0.0, the runtime follows
// from the file extension - and the script host is added to the needs.
// Returns nothing without a marker or with an unreadable object.
AKASHI_LIBRARY_EXPORT std::optional<PluginInfo> readScriptHeader(const QString &f_file_path);

// What a script host with one file per plugin returns from findPlugins():
// the files in the runtime's own folder, <plugin dir>/<runtime>, that fit
// the pattern and have a header. Creates the folder when it is missing.
AKASHI_LIBRARY_EXPORT QList<PluginInfo> findScriptPlugins(const QString &f_plugin_dir, const QString &f_runtime, const QString &f_pattern);

} // namespace akashi
