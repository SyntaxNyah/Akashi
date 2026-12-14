#pragma once

// The packets of the chat outside the courtroom, and of the courtroom's look.
// Each can be read and written, so a server and a client share them. A packet
// that is too short reads as nothing.

#include "protocol/export.h"
#include "protocol/packet.h"

#include <QString>
#include <QStringList>

#include <optional>

namespace ao2 {

// CT: a chat line, or a command when it starts with a slash.
struct PROTOCOL_EXPORT ChatToServer
{
    QString name;
    QString message;

    static std::optional<ChatToServer> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// CMD: a command without its slash. Each argument has its own value, so one can
// have spaces in it. The name is the one a CT would have.
struct PROTOCOL_EXPORT CommandToServer
{
    QString name;
    QString command;
    QStringList arguments;

    static std::optional<CommandToServer> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// CML: the client wants the list of commands, now and whenever it changes.
struct PROTOCOL_EXPORT CommandListToServer
{
    static std::optional<CommandListToServer> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// CML: the commands a player can use. Each value is one command as a JSON
// object; CommandRegistry::describe() says what is in it.
struct PROTOCOL_EXPORT CommandListToClient
{
    QStringList commands;

    static std::optional<CommandListToClient> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// STL: the client wants a page of settings, now and whenever it changes. Without
// a name it wants the list of pages.
struct PROTOCOL_EXPORT SettingListToServer
{
    QString page;

    static std::optional<SettingListToServer> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// STL: the settings of a page, or the pages when page is empty. Each value is
// a JSON object; SettingPages says what is in it.
struct PROTOCOL_EXPORT SettingListToClient
{
    QString page;
    QStringList settings;

    static std::optional<SettingListToClient> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// CT: a chat line. Clients show lines from the server in another colour.
struct PROTOCOL_EXPORT ChatToClient
{
    QString name;
    QString message;
    std::optional<bool> from_server = std::nullopt;

    static std::optional<ChatToClient> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// BB: a message in its own window.
struct PROTOCOL_EXPORT NoticeToClient
{
    QString message;

    static std::optional<NoticeToClient> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// SP: the position in the courtroom the client has from now on.
struct PROTOCOL_EXPORT PositionToClient
{
    QString position;

    static std::optional<PositionToClient> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// BN: the background of the area, and the position it shows.
struct PROTOCOL_EXPORT BackgroundToClient
{
    QString background;
    std::optional<QString> position = std::nullopt;

    static std::optional<BackgroundToClient> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// ST: switches the client to another part of its theme.
struct PROTOCOL_EXPORT SubthemeToClient
{
    QString name;
    std::optional<bool> reload = std::nullopt;

    static std::optional<SubthemeToClient> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// ARUP: one value of every area the client sees, in the order of its area list.
struct PROTOCOL_EXPORT AreaUpdateToClient
{
    int type = 0; // 0 players, 1 status, 2 owners, 3 lock
    QStringList values;

    static std::optional<AreaUpdateToClient> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// FA: the names of the areas the client sees.
struct PROTOCOL_EXPORT AreaListToClient
{
    QStringList names;

    static std::optional<AreaListToClient> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

} // namespace ao2
