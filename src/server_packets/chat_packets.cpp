#include "server_packets/chat_packets.h"

#include "akashi/log_event.h"
#include "akashi/permissions.h"
#include "core/actions/ooc_chat_actions.h"
#include "core/client_identity.h"
#include "core/client_login.h"
#include "core/client_person.h"
#include "core/command_service.h"
#include "core/list_sender.h"
#include "core/server_settings.h"
#include "core/setting_pages.h"
#include "core/text_filter_registry.h"
#include "log/log.h"
#include "packets/packet_registry.h"
#include "packets/text_utils.h"
#include "protocol/ao2/chat.h"
#include "protocol/ao2/names.h"
#include "server_packets/packet_helpers.h"
#include "world/area.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

#include <functional>
#include <utility>

namespace akashi::packets {

ChatPackets::ChatPackets(const ServerSettings &f_settings, OocChatActions &f_ooc_chat_actions, const CommandService &f_commands, const SettingPages &f_pages, ListSender &f_lists, const TextFilterRegistry &f_text_filters, const ClientLogin &f_login, Log &f_log) :
    m_settings(f_settings),
    m_ooc_chat_actions(f_ooc_chat_actions),
    m_commands(f_commands),
    m_pages(f_pages),
    m_lists(f_lists),
    m_text_filters(f_text_filters),
    m_login(f_login),
    m_log(f_log)
{}

void ChatPackets::registerIn(PacketRegistry &f_registry)
{
    const QString l_owner = QStringLiteral("core");
    f_registry.registerHandler({ao2::HEADER_CT, permission::user}, std::bind_front(&ChatPackets::say, this), l_owner);
    f_registry.registerHandler({ao2::HEADER_CMD, permission::user}, std::bind_front(&ChatPackets::command, this), l_owner);
    f_registry.registerHandler({ao2::HEADER_CML, permission::user}, std::bind_front(&ChatPackets::listCommands, this), l_owner);
    f_registry.registerHandler({ao2::HEADER_STL, permission::user}, std::bind_front(&ChatPackets::listSettings, this), l_owner);
}

// An OOC mute silences the chat, not the doors: the login flow stays open (a
// sanction must never block authentication - a stored mute would otherwise
// brick the account forever), and an authenticated moderator keeps their
// commands, since a sanction may suppress speech but never strip a
// role-granted tool. f_command is empty for a chat line.
static bool mayWrite(const QString &f_command, ClientIdentity &f_identity)
{
    const ClientPerson &l_person = f_identity.person();
    if (f_identity.canPerform(permission::ooc_chat) || l_person.is_in_login_prompt || f_command == QStringLiteral("login") ||
        (!f_command.isEmpty() && l_person.isAuthenticated())) {
        return true;
    }
    f_identity.sendServerMessage("You are OOC muted, and cannot speak.");
    return false;
}

// Takes the name that came along. A refused one never commits, so it neither
// sticks as session state nor sends a player update for a rejected rename.
bool ChatPackets::takeName(const QString &f_name, ClientIdentity &f_identity) const
{
    static const QRegularExpression s_forbidden("\\[|\\]|\\{|\\}|\\#|\\$|\\%|\\&");
    QString l_name = stripZalgo(f_name);
    l_name.replace(s_forbidden, "");
    // Impersonation and empty name protection.
    if (l_name.trimmed().replace("​", "").isEmpty() || l_name == m_settings.nickname()) {
        return false;
    }
    if (l_name.size() > 30) {
        f_identity.sendServerMessage("Your name is too long! Please limit it to under 30 characters.");
        return false;
    }
    f_identity.setOocName(l_name);
    return true;
}

bool ChatPackets::fits(const QString &f_line) const { return !f_line.isEmpty() && f_line.size() <= m_settings.maximum_characters(); }

void ChatPackets::runLine(const QString &f_line, ClientIdentity &f_identity) const
{
    if (!f_line.startsWith(QLatin1Char('/'))) {
        return;
    }
    QStringList l_arguments = f_line.split(" ", Qt::SkipEmptyParts);
    const QString l_command = l_arguments.takeFirst().trimmed().toLower().mid(1);
    run(l_command, l_arguments, f_identity);
}

void ChatPackets::run(const QString &f_command, const QStringList &f_arguments, ClientIdentity &f_identity) const
{
    m_log.add(LogEvent{.type = log_type::CMD,
                       .area = f_identity.area()->name(),
                       .char_name = f_identity.character() + " " + f_identity.showname(),
                       .ooc_name = f_identity.oocName(),
                       .ipid = f_identity.person().ipid,
                       .message = f_command,
                       .args = m_commands.withoutSecrets(f_command, f_arguments).join(QStringLiteral(" "))});
    // It may change what can be typed next, like a saved testimony.
    m_lists.checkPlayer(&f_identity);
    m_commands.runFor(f_identity, f_command, f_arguments);
}

void ChatPackets::say(const Packet &f_packet, ClientIdentity &f_identity) const
{
    const auto l_ooc = ao2::ChatToServer::read(f_packet);
    if (!l_ooc) {
        return;
    }
    const QString l_typed = l_ooc->message.trimmed();
    const QString l_command = l_typed.startsWith(QLatin1Char('/')) ? l_typed.mid(1).section(QLatin1Char(' '), 0, 0).toLower() : QString();
    if (!mayWrite(l_command, f_identity) || !takeName(l_ooc->name, f_identity)) {
        return;
    }

    // A client in the login prompt is sending its password, not a chat line.
    if (f_identity.person().is_in_login_prompt) {
        m_login.answerPrompt(f_identity, l_ooc->message);
        return;
    }

    const QString l_message = stripZalgo(l_ooc->message);
    if (!fits(l_message)) {
        return;
    }

    if (!l_message.startsWith(QLatin1Char('/'))) {
        replyWith(f_identity, m_ooc_chat_actions.say(f_identity.actor(), f_identity.areaId(), {.message = l_message}));
        return;
    }

    // Commands can carry chat too, so the filters see what was typed.
    runLine(m_text_filters.apply(f_identity, l_message, TextChannel::Ooc).value_or(QString()), f_identity);
}

// The same as a command in a CT, without the line of text around it.
void ChatPackets::command(const Packet &f_packet, ClientIdentity &f_identity) const
{
    const auto l_packet = ao2::CommandToServer::read(f_packet);
    if (!l_packet) {
        return;
    }
    const QString l_command = l_packet->command.trimmed().toLower();
    if (l_command.isEmpty() || !mayWrite(l_command, f_identity) || !takeName(l_packet->name, f_identity)) {
        return;
    }

    const QString l_sent = QLatin1Char('/') + QStringList(QStringList{l_packet->command} + l_packet->arguments).join(QLatin1Char(' '));
    // The client does not know about the prompt. A password that starts
    // with a slash looks like a command to it, and must not end in a log.
    if (f_identity.person().is_in_login_prompt) {
        m_login.answerPrompt(f_identity, l_sent);
        return;
    }

    const QString l_line = stripZalgo(l_sent);
    if (!fits(l_line)) {
        f_identity.sendServerMessage(QStringLiteral("That is too long, %1 characters are the most.").arg(m_settings.maximum_characters()));
        return;
    }
    const auto l_filtered = m_text_filters.apply(f_identity, l_line, TextChannel::Ooc);
    if (l_filtered != l_sent) {
        // The filters change a line, and then its parts are no longer known.
        runLine(l_filtered.value_or(QString()), f_identity);
        return;
    }
    QStringList l_arguments = l_packet->arguments;
    l_arguments.removeAll(QString());
    run(l_command, l_arguments, f_identity);
}

static QString toText(const QJsonObject &f_object) { return QString::fromUtf8(QJsonDocument(f_object).toJson(QJsonDocument::Compact)); }

void ChatPackets::listCommands(const Packet &, ClientIdentity &f_identity) const
{
    m_lists.sendTo(f_identity, ao2::HEADER_CML, [this](const ClientIdentity &f_player) {
        QStringList l_list;
        const QStringList l_names = m_commands.namesByGroup();
        for (const QString &l_name : l_names) {
            const QJsonObject l_command = m_commands.describe(l_name, std::bind_front(&ClientIdentity::canPerform, &f_player));
            if (!l_command.isEmpty()) {
                l_list.append(toText(l_command));
            }
        }
        return ao2::CommandListToClient{.commands = l_list}.write();
    });
}

void ChatPackets::listSettings(const Packet &f_packet, ClientIdentity &f_identity) const
{
    const auto l_packet = ao2::SettingListToServer::read(f_packet);
    if (!l_packet) {
        return;
    }
    const QString l_page = l_packet->page;
    const auto l_maker = [this, l_page](const ClientIdentity &f_player) {
        ao2::SettingListToClient l_list{.page = l_page};
        const QList<QJsonObject> l_entries = l_page.isEmpty() ? m_pages.pagesFor(f_player) : m_pages.settingsFor(f_player, l_page);
        for (const QJsonObject &l_entry : l_entries) {
            l_list.settings.append(toText(l_entry));
        }
        return l_list.write();
    };
    // A name that somebody made up is answered, but not kept.
    if (!l_page.isEmpty() && !m_pages.mayOpen(f_identity, l_page)) {
        f_identity.sendPacket(l_maker(f_identity));
        return;
    }
    m_lists.sendTo(f_identity, ao2::HEADER_STL + QLatin1Char('#') + l_page, l_maker);
}

} // namespace akashi::packets
