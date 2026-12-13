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

class OocHandler : public PacketHandler
{
  public:
    void handle(const Packet &f_packet, PacketContext &f_context) const override
    {
        const auto l_ooc = ao2::ChatToServer::read(f_packet);
        if (!l_ooc) {
            return;
        }
        // An OOC mute silences the chat, not the doors: the login flow
        // stays open (a sanction must never block authentication - a
        // stored mute would otherwise brick the account forever), and an
        // authenticated moderator keeps their commands, since a sanction
        // may suppress speech but never strip a role-granted tool.
        if (!f_context.canUseOocChat()) {
            const QString l_line = l_ooc->message.trimmed();
            const QString l_verb = l_line.startsWith(QLatin1Char('/'))
                                       ? l_line.mid(1).section(QLatin1Char(' '), 0, 0).toLower()
                                       : QString();
            const bool l_login_door = f_context.isInLoginPrompt() || l_verb == QStringLiteral("login");
            const bool l_staff_tool = !l_verb.isEmpty() && f_context.isAuthenticated();
            if (!l_login_door && !l_staff_tool) {
                f_context.sendServerMessage("You are OOC muted, and cannot speak.");
                return;
            }
        }

        // The name checks run against the sanitized local; a refused name
        // never commits, so it neither sticks as session state nor sends a
        // player update for a rejected rename.
        static const QRegularExpression l_forbidden("\\[|\\]|\\{|\\}|\\#|\\$|\\%|\\&");
        QString l_name = stripZalgo(l_ooc->name);
        l_name.replace(l_forbidden, "");
        // Impersonation and empty name protection.
        if (l_name.trimmed().replace("​", "").isEmpty() || l_name == f_context.serverNickname()) {
            return;
        }

        if (l_name.size() > 30) {
            f_context.sendServerMessage("Your name is too long! Please limit it to under 30 characters.");
            return;
        }
        f_context.setOocName(l_name);

        // A client in the login prompt is sending its password, not a chat line.
        if (f_context.isInLoginPrompt()) {
            f_context.attemptLogin(l_ooc->message);
            return;
        }

        QString l_message = stripZalgo(l_ooc->message);
        if (l_message.size() == 0 || l_message.size() > f_context.maxMessageLength()) {
            return;
        }

        // The registry chain guards OOC too; only filters registered for
        // the OOC channel run here, which is the word filter by default.
        const auto l_filtered = f_context.applyTextFilters(l_message, TextChannel::Ooc);
        if (!l_filtered) {
            return;
        }
        l_message = *l_filtered;

        if (l_message.at(0) == '/') {
            QStringList l_arguments = l_message.split(" ", Qt::SkipEmptyParts);
            const QString l_command = l_arguments.takeFirst().trimmed().toLower().mid(1);
            f_context.runCommand(l_command, l_arguments);
            return;
        }

        // Commands returned above; only plain chat lines are checked by rules.
        if (const auto l_rule_block = f_context.checkBeforeRule(AreaEvents::OocMessageSent, {{QStringLiteral("message"), l_message}})) {
            f_context.sendServerMessage(*l_rule_block);
            return;
        }

        f_context.broadcastOoc(l_message);
        f_context.runAfterRule(AreaEvents::OocMessageSent, {{QStringLiteral("message"), l_message}});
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

        // Evidence access is enforced by the check_evidence_access floor rule.
        auto l_rule_block = f_context.checkBeforeRule(AreaEvents::EvidenceRemoved, {});
        if (l_rule_block) {
            f_context.sendServerMessage(*l_rule_block);
            return;
        }
        const bool l_deleted = l_delete->index >= 0 && l_delete->index < f_context.evidenceCount();
        if (l_deleted) {
            f_context.deleteEvidence(l_delete->index);
        }
        f_context.sendEvidenceList();
        if (l_deleted) {
            f_context.runAfterRule(AreaEvents::EvidenceRemoved, {});
        }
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

        // Evidence access is enforced by the check_evidence_access floor rule.
        auto l_rule_block = f_context.checkBeforeRule(AreaEvents::EvidenceEdited, {});
        if (l_rule_block) {
            f_context.sendServerMessage(*l_rule_block);
            return;
        }
        if (l_edit->index < 0 || l_edit->index >= f_context.evidenceCount()) {
            return;
        }

        // The hidden-CM owner tagging happens inside the evidence path.
        f_context.replaceEvidence(l_edit->index, l_edit->evidence.name, l_edit->evidence.description, l_edit->evidence.image);
        f_context.sendEvidenceList();
        f_context.runAfterRule(AreaEvents::EvidenceEdited, {});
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
    f_handlers.registerHandler({ao2::HEADER_DE, permission::user}, std::make_shared<EvidenceDeleteHandler>(), l_owner);
    f_handlers.registerHandler({ao2::HEADER_EE, permission::user}, std::make_shared<EvidenceEditHandler>(), l_owner);
    f_handlers.registerHandler({ao2::HEADER_SETCASE, permission::user}, std::make_shared<CasingPreferencesHandler>(), l_owner);
    f_handlers.registerHandler({ao2::HEADER_CASEA, permission::user}, std::make_shared<CaseAnnouncementHandler>(), l_owner);
}

} // namespace akashi
