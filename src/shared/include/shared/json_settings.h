#pragma once

// Server internals: this can change with any server build. A plugin that
// includes it lists "internals" in its plugin.json and is rebuilt with every
// server.

#include "akashi_core_export.h"

#include <QSettings>

// QSettings support for JSON config files.
class AKASHI_CORE_EXPORT JsonSettings
{
  public:
    // The QSettings format for JSON files, registered on first use.
    static QSettings::Format format();

  private:
    static bool readJsonFile(QIODevice &device, QSettings::SettingsMap &map);
    static bool writeJsonFile(QIODevice &device, const QSettings::SettingsMap &map);
};
