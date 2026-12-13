#pragma once

// Server internals: this can change with any server build. A plugin that
// includes it lists "internals" in its plugin.json and is rebuilt with every
// server.

#include <QHash>
#include <QString>

namespace akashi {

// The per-area settings a server owner tunes: seeded from the areas config
// file when the area is built, toggled by commands while the server runs.
// Live play state - documents, music, testimony, judge bars - is not a
// setting and lives elsewhere.
struct AreaSettings
{
    QString background = QStringLiteral("gs4");
    bool protected_area = false;
    bool iniswap_allowed = true;
    bool background_locked = false;
    bool blankposting_allowed = true;
    QString area_message;
    bool send_area_message_on_join = false;
    bool force_immediate = false;
    bool music_allowed = true;
    bool shownames_allowed = true;
    bool ignore_background_list = false;
    bool jukebox_enabled = false;
    bool play_command_enabled = false;
    bool wtce_allowed = true;
    bool shouts_allowed = true;
    bool medieval_mode = false;
};

// Those that are either on or off and can be changed while the server runs, by
// the name that plugins use.
inline const QHash<QString, bool AreaSettings::*> &areaSwitches()
{
    static const QHash<QString, bool AreaSettings::*> s_switches = {
        {QStringLiteral("iniswap_allowed"), &AreaSettings::iniswap_allowed},
        {QStringLiteral("background_locked"), &AreaSettings::background_locked},
        {QStringLiteral("blankposting_allowed"), &AreaSettings::blankposting_allowed},
        {QStringLiteral("send_area_message_on_join"), &AreaSettings::send_area_message_on_join},
        {QStringLiteral("force_immediate"), &AreaSettings::force_immediate},
        {QStringLiteral("music_allowed"), &AreaSettings::music_allowed},
        {QStringLiteral("ignore_background_list"), &AreaSettings::ignore_background_list},
        {QStringLiteral("jukebox_enabled"), &AreaSettings::jukebox_enabled},
        {QStringLiteral("wtce_allowed"), &AreaSettings::wtce_allowed},
        {QStringLiteral("shouts_allowed"), &AreaSettings::shouts_allowed},
        {QStringLiteral("medieval_mode"), &AreaSettings::medieval_mode},
    };
    return s_switches;
}

} // namespace akashi
