#include "server_packets/modcall_packets.h"

#include "akashi/event.h"
#include "akashi/log_event.h"
#include "akashi/permissions.h"
#include "core/client_identity.h"
#include "core/client_person.h"
#include "core/player_directory.h"
#include "core/server_settings.h"
#include "log/log.h"
#include "log/text_log_writer.h"
#include "packets/packet_registry.h"
#include "protocol/ao2/moderation.h"
#include "protocol/ao2/names.h"
#include "world/area.h"
#include "world/rule_registry.h"

#include <functional>

namespace akashi::packets {

ModcallPackets::ModcallPackets(const ServerSettings &f_settings, const PlayerDirectory &f_players, Log &f_log, TextLogWriter &f_text_log, RuleRegistry &f_rules, ServiceRegistry *f_services) :
    m_settings(f_settings),
    m_players(f_players),
    m_log(f_log),
    m_text_log(f_text_log),
    m_rules(f_rules),
    m_services(f_services)
{}

void ModcallPackets::registerIn(PacketRegistry &f_registry)
{
    const QString l_owner = QStringLiteral("core");
    f_registry.registerHandler({ao2::HEADER_ZZ, permission::user}, std::bind_front(&ModcallPackets::call, this), l_owner);
}

void ModcallPackets::call(const Packet &f_packet, ClientIdentity &f_identity) const
{
    const auto l_modcall = ao2::ModcallToServer::read(f_packet);
    if (!l_modcall) {
        return;
    }

    const QString l_caller = f_identity.oocName().isEmpty() ? f_identity.character() : f_identity.oocName();
    QString l_notice = "!!!MODCALL!!!\nArea: " + f_identity.area()->name() +
                       "\nCaller: [" + QString::number(f_identity.id()) + "]" + l_caller + "\n";
    QString l_reason = l_modcall->reason;
    if (l_modcall->player_id != -1) {
        if (const ClientIdentity *l_target = m_players.identityById(l_modcall->player_id)) {
            l_notice.append("Regarding: " + l_target->oocName() + "\n");
            l_reason.append(" (Regarding: " + l_target->oocName() + ")");
        }
    }
    l_notice.append("Reason: " + l_modcall->reason);

    const Packet l_packet = ao2::ModcallToClient{.message = l_notice}.write();
    const QList<ClientPerson *> l_clients = m_players.clients();
    for (ClientPerson *l_client : l_clients) {
        if (l_client->active_identity->canPerform(permission::receive_modcalls)) {
            l_client->write(l_packet);
        }
    }
    record(l_reason, f_identity);
}

void ModcallPackets::record(const QString &f_reason, const ClientIdentity &f_identity) const
{
    const int l_session_id = f_identity.person().sessionId();
    const QString l_area_name = f_identity.area()->name();
    m_log.add(LogEvent{.type = log_type::Modcall,
                       .area = l_area_name,
                       .char_name = f_identity.character() + " " + f_identity.showname(),
                       .ooc_name = f_identity.oocName(),
                       .ipid = f_identity.person().ipid,
                       .client_id = QString::number(l_session_id),
                       .message = f_reason});
    if (m_settings.loggingMode() == QStringLiteral("modcall")) {
        m_text_log.writeReport(QStringLiteral("modcall"), l_area_name, m_log.recent(l_area_name));
    }

    const ModcallEvent l_event{
        .client_session_id = l_session_id,
        .client_identity_id = f_identity.id(),
        .area_id = f_identity.areaId(),
        .area_name = l_area_name,
        .char_name = f_identity.character(),
        .ooc_name = f_identity.oocName(),
        .ipid = f_identity.person().ipid,
        .reason = f_reason};
    m_rules.publish(ModcallEvent::id, eventToMap(l_event), m_services, f_identity.id(), l_session_id);
}

} // namespace akashi::packets
