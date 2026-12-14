#pragma once

#include "akashi_core_export.h"

#include <QStringList>

class ServerSettings;

namespace akashi {
class ClientIdentity;
class ClientLogin;
class CommandService;
class ListSender;
class Log;
class OocChatActions;
class Packet;
class PacketRegistry;
class SettingPages;
class TextFilterRegistry;
}

namespace akashi::packets {

// What somebody types out of character: chat lines, commands and the password after
// /login. Also the lists that help with commands.
class AKASHI_CORE_EXPORT ChatPackets
{
  public:
    ChatPackets(const ServerSettings &f_settings, OocChatActions &f_ooc_chat_actions, const CommandService &f_commands, const SettingPages &f_pages, ListSender &f_lists, const TextFilterRegistry &f_text_filters, const ClientLogin &f_login, Log &f_log);

    // It has to live as long as the packets are handled.
    void registerIn(PacketRegistry &f_registry);

  private:
    void say(const Packet &f_packet, ClientIdentity &f_identity) const;
    void command(const Packet &f_packet, ClientIdentity &f_identity) const;
    void listCommands(const Packet &f_packet, ClientIdentity &f_identity) const;
    void listSettings(const Packet &f_packet, ClientIdentity &f_identity) const;

    bool takeName(const QString &f_name, ClientIdentity &f_identity) const;
    // Whether a line is one that the server takes.
    bool fits(const QString &f_line) const;
    // A command as it was typed, with the slash.
    void runLine(const QString &f_line, ClientIdentity &f_identity) const;
    void run(const QString &f_command, const QStringList &f_arguments, ClientIdentity &f_identity) const;

    const ServerSettings &m_settings;
    OocChatActions &m_ooc_chat_actions;
    const CommandService &m_commands;
    const SettingPages &m_pages;
    ListSender &m_lists;
    const TextFilterRegistry &m_text_filters;
    const ClientLogin &m_login;
    Log &m_log;
};

} // namespace akashi::packets
