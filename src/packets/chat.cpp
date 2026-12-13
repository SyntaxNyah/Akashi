#include "packets/chat.h"

#include "akashi/area_rule.h"
#include "akashi/permissions.h"
#include "packets/packet_registry.h"
#include "packets/text_utils.h"
#include "protocol/ao2/casing.h"
#include "protocol/ao2/chat.h"
#include "protocol/ao2/evidence.h"
#include "protocol/ao2/names.h"

#include <QRegularExpression>

namespace akashi {

namespace {

// An OOC mute silences the chat, not the doors: the login flow stays open (a
// sanction must never block authentication - a stored mute would otherwise
// brick the account forever), and an authenticated moderator keeps their
// commands, since a sanction may suppress speech but never strip a
// role-granted tool. f_command is empty for a chat line.
static bool mayWrite(const QString &f_command, PacketContext &f_context)
{
    if (f_context.canUseOocChat() || f_context.isInLoginPrompt() || f_command == QStringLiteral("login") ||
        (!f_command.isEmpty() && f_context.isAuthenticated())) {
        return true;
    }
    f_context.sendServerMessage("You are OOC muted, and cannot speak.");
    return false;
}

// Takes the name that came along. A refused one never commits, so it neither
// sticks as session state nor sends a player update for a rejected rename.
static bool takeName(const QString &f_name, PacketContext &f_context)
{
    static const QRegularExpression l_forbidden("\\[|\\]|\\{|\\}|\\#|\\$|\\%|\\&");
    QString l_name = stripZalgo(f_name);
    l_name.replace(l_forbidden, "");
    // Impersonation and empty name protection.
    if (l_name.trimmed().replace("​", "").isEmpty() || l_name == f_context.serverNickname()) {
        return false;
    }
    if (l_name.size() > 30) {
        f_context.sendServerMessage("Your name is too long! Please limit it to under 30 characters.");
        return false;
    }
    f_context.setOocName(l_name);
    return true;
}

// Whether a line is one that the server takes.
static bool fits(const QString &f_line, const PacketContext &f_context)
{
    return !f_line.isEmpty() && f_line.size() <= f_context.maxMessageLength();
}

static void runLine(const QString &f_line, PacketContext &f_context)
{
    if (!f_line.startsWith(QLatin1Char('/'))) {
        return;
    }
    QStringList l_arguments = f_line.split(" ", Qt::SkipEmptyParts);
    const QString l_command = l_arguments.takeFirst().trimmed().toLower().mid(1);
    f_context.runCommand(l_command, l_arguments);
}

class OocHandler : public PacketHandler
{
  public:
    void handle(const Packet &f_packet, PacketContext &f_context) const override
    {
        const auto l_ooc = ao2::ChatToServer::read(f_packet);
        if (!l_ooc) {
            return;
        }
        const QString l_typed = l_ooc->message.trimmed();
        const QString l_command = l_typed.startsWith(QLatin1Char('/')) ? l_typed.mid(1).section(QLatin1Char(' '), 0, 0).toLower() : QString();
        if (!mayWrite(l_command, f_context) || !takeName(l_ooc->name, f_context)) {
            return;
        }

        // A client in the login prompt is sending its password, not a chat line.
        if (f_context.isInLoginPrompt()) {
            f_context.attemptLogin(l_ooc->message);
            return;
        }

        const QString l_message = stripZalgo(l_ooc->message);
        if (!fits(l_message, f_context)) {
            return;
        }

        if (!l_message.startsWith(QLatin1Char('/'))) {
            f_context.sayOoc(l_message);
            return;
        }

        // Commands can carry chat too, so the filters see what was typed.
        runLine(f_context.applyTextFilters(l_message, TextChannel::Ooc).value_or(QString()), f_context);
    }
};

// CMD: the same as a command in a CT, without the line of text around it.
class CommandPacketHandler : public PacketHandler
{
  public:
    void handle(const Packet &f_packet, PacketContext &f_context) const override
    {
        const auto l_packet = ao2::CommandToServer::read(f_packet);
        if (!l_packet) {
            return;
        }
        const QString l_command = l_packet->command.trimmed().toLower();
        if (l_command.isEmpty() || !mayWrite(l_command, f_context) || !takeName(l_packet->name, f_context)) {
            return;
        }

        const QString l_sent = QLatin1Char('/') + QStringList(QStringList{l_packet->command} + l_packet->arguments).join(QLatin1Char(' '));
        // The client does not know about the prompt. A password that starts
        // with a slash looks like a command to it, and must not end in a log.
        if (f_context.isInLoginPrompt()) {
            f_context.attemptLogin(l_sent);
            return;
        }

        const QString l_line = stripZalgo(l_sent);
        if (!fits(l_line, f_context)) {
            return;
        }
        const auto l_filtered = f_context.applyTextFilters(l_line, TextChannel::Ooc);
        if (l_filtered != l_sent) {
            // The filters change a line, and then its parts are no longer known.
            runLine(l_filtered.value_or(QString()), f_context);
            return;
        }
        QStringList l_arguments = l_packet->arguments;
        l_arguments.removeAll(QString());
        f_context.runCommand(l_command, l_arguments);
    }
};

class CommandListHandler : public PacketHandler
{
  public:
    void handle(const Packet &, PacketContext &f_context) const override
    {
        f_context.sendCommandList();
    }
};

class EvidenceDeleteHandler : public PacketHandler
{
  public:
    void handle(const Packet &f_packet, PacketContext &f_context) const override
    {
        const auto l_delete = ao2::EvidenceDeleteToServer::read(f_packet);
        if (!l_delete) {
            return;
        }

        f_context.removeEvidence(l_delete->index);
    }
};

class EvidenceEditHandler : public PacketHandler
{
  public:
    void handle(const Packet &f_packet, PacketContext &f_context) const override
    {
        const auto l_edit = ao2::EvidenceEditToServer::read(f_packet);
        if (!l_edit) {
            return;
        }

        f_context.editEvidence(l_edit->index, l_edit->evidence);
    }
};

class CasingPreferencesHandler : public PacketHandler
{
  public:
    void handle(const Packet &f_packet, PacketContext &f_context) const override
    {
        const auto l_casing = ao2::CasingToServer::read(f_packet);
        if (!l_casing) {
            return;
        }
        if (l_casing->roles.size() != 5) {
            return;
        }
        f_context.setCasingPreferences(l_casing->roles);
    }
};

class CaseAnnouncementHandler : public PacketHandler
{
  public:
    void handle(const Packet &f_packet, PacketContext &f_context) const override
    {
        const auto l_case = ao2::CaseToServer::read(f_packet);
        if (!l_case) {
            return;
        }
        if (l_case->roles.size() != 5) {
            return;
        }

        static const QStringList l_roles = {"defense attorney", "prosecutor", "judge", "jurors", "stenographer"};
        QStringList l_needed_roles;
        for (int i = 0; i < 5; i++) {
            if (l_case->roles.at(i)) {
                l_needed_roles.append(l_roles.at(i));
            }
        }
        if (l_needed_roles.isEmpty()) {
            return;
        }

        const QString l_announcer = f_context.oocName().isEmpty() ? f_context.character() : f_context.oocName();
        const QString l_alert = "=== Case Announcement ===\r\n" + l_announcer + " needs " + l_needed_roles.join(", ") +
                                " for " + (l_case->title.isEmpty() ? "a case" : l_case->title) + "!";

        f_context.broadcastCaseAlert(l_case->roles, ao2::CaseToClient{.message = l_alert, .roles = l_case->roles}.write());
    }
};

} // namespace

void registerChatPackets(PacketRegistry &f_handlers)
{
    const QString l_owner = QStringLiteral("core");

    f_handlers.registerHandler({ao2::HEADER_CT, permission::user}, std::make_shared<OocHandler>(), l_owner);
    f_handlers.registerHandler({ao2::HEADER_CMD, permission::user}, std::make_shared<CommandPacketHandler>(), l_owner);
    f_handlers.registerHandler({ao2::HEADER_CML, permission::user}, std::make_shared<CommandListHandler>(), l_owner);
    f_handlers.registerHandler({ao2::HEADER_DE, permission::user}, std::make_shared<EvidenceDeleteHandler>(), l_owner);
    f_handlers.registerHandler({ao2::HEADER_EE, permission::user}, std::make_shared<EvidenceEditHandler>(), l_owner);
    f_handlers.registerHandler({ao2::HEADER_SETCASE, permission::user}, std::make_shared<CasingPreferencesHandler>(), l_owner);
    f_handlers.registerHandler({ao2::HEADER_CASEA, permission::user}, std::make_shared<CaseAnnouncementHandler>(), l_owner);
}

} // namespace akashi
