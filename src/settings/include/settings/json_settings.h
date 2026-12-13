#pragma once

#include "akashi/library_export.h"

#include <QSettings>

// QSettings support for JSON config files.
class AKASHI_LIBRARY_EXPORT JsonSettings
{
  public:
    // The QSettings format for JSON files, registered on first use.
    static QSettings::Format format();

  private:
    static bool readJsonFile(QIODevice &device, QSettings::SettingsMap &map);
    static bool writeJsonFile(QIODevice &device, const QSettings::SettingsMap &map);
};
