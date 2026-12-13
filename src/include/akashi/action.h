#pragma once

#include <QString>
#include <QVariantMap>

#include <functional>
#include <optional>

namespace akashi {

// An action is one thing that happens in an area, like "play_music". Whoever
// starts it, all of them go through the same steps: is it allowed, plugins
// change it, plugins check it, it is done, everyone is told. A plugin that
// fails before everyone is told makes the whole action fail, and nothing has
// changed.

// Why something did not happen, in words for the one who asked. Nothing means
// that it did.
using Refusal = std::optional<QString>;

// Who does it. All of this is copied, so it is still right after the player
// has left.
struct Actor
{
    // The connection. -1 when the server or a plugin does it.
    int client_session_id = -1;
    // The number that players see. One connection can have several of them.
    int client_identity_id = -1;
    // The place of the character in the character list, or -1 without one.
    int character_id = -1;
    QString character;
    // The name shown in in-character chat. Empty when the player set none.
    QString showname;
    QString ooc_name;
    QString ipid;

    bool isPlayer() const { return client_identity_id >= 0; }
    QString displayName() const { return showname.isEmpty() ? character : showname; }
    // The character of a player, or the name of the server or plugin.
    QString characterOrName() const { return isPlayer() ? character : showname; }

    // The server or a plugin, under the name that players get to see.
    static Actor server(const QString &f_name) { return {.showname = f_name}; }
};

struct ActionInfo
{
    QString action;
    Actor actor;
    int area_id = -1;
    // What the action consists of, by name. Each action lists its own.
    QVariantMap values;
    // The same before any plugin changed it.
    QVariantMap original;
};

// Gives values new contents before anybody checks them. An unknown name or
// something of the wrong type makes the whole action fail.
using ActionChange = std::function<void(const ActionInfo &f_info, QVariantMap &f_values)>;
// Refuses an action.
using ActionCheck = std::function<Refusal(const ActionInfo &f_info)>;
// Changes what one client is told about an action that has happened. False
// tells that client nothing.
using ActionView = std::function<bool(const ActionInfo &f_info, int f_identity_id, QVariantMap &f_values)>;
// Hears of an action after everybody was told.
using ActionDone = std::function<void(const ActionInfo &f_info)>;

} // namespace akashi
