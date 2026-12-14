// AI-generated: written by Claude.
#pragma once

#include "akashi_core_export.h"

#include <QJsonObject>
#include <QList>
#include <QString>

#include <optional>

namespace akashi {

class ClientIdentity;
class CommandRegistry;
class ConfigEntry;
class ConfigStore;

// The settings that a client can show in a window, in pages: "area" for the
// area somebody stands in, "server" for config.json and "plugin/" and an id
// for what a plugin declared. Only shows what somebody may see, and says which
// command changes it; the changing itself is up to the commands.
class AKASHI_CORE_EXPORT SettingPages
{
  public:
    SettingPages(ConfigStore &f_config, const CommandRegistry &f_commands);

    // The pages somebody may open: their name as "page", and a title.
    QList<QJsonObject> pagesFor(const ClientIdentity &f_identity) const;
    bool mayOpen(const ClientIdentity &f_identity, const QString &f_page) const;

    // The settings of a page. Each has name, title, type, description and value.
    // The types are yes_no, choice, number, decimal, time, text, long_text, url,
    // color, list and table, which is a JSON list that can only be looked at. And
    // where they apply:
    //   group               the heading it belongs under
    //   icon                the picture of that group, on its first setting
    //   choices, min, max   what it can be
    //   secret, is_set      a value that is not shown, and whether there is one
    //   restart             it counts after a restart
    //   command             changes it, with the new value as the last argument
    //   commands            by value, a command for exactly this one; "" clears it
    //   refusal             why this player cannot change it
    // Empty for a page that this player may not open.
    QList<QJsonObject> settingsFor(const ClientIdentity &f_identity, const QString &f_page) const;

    // The file behind a page of /config, empty when it has none.
    QString fileOf(const QString &f_page) const;
    // Why somebody may not change a setting of /config, or nothing.
    static std::optional<QString> refusalFor(const ClientIdentity &f_identity, const ConfigEntry &f_entry);
    static bool maySee(const ClientIdentity &f_identity, const ConfigEntry &f_entry);

  private:
    QList<QJsonObject> areaSettings(const ClientIdentity &f_identity) const;
    QList<QJsonObject> fileSettings(const ClientIdentity &f_identity, const QString &f_page) const;

    ConfigStore &m_config;
    const CommandRegistry &m_commands;
};

} // namespace akashi
