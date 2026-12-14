#include "server_packets/casing_packets.h"

#include "akashi/permissions.h"
#include "core/client_identity.h"
#include "core/client_person.h"
#include "core/player_directory.h"
#include "packets/packet_registry.h"
#include "protocol/ao2/casing.h"
#include "protocol/ao2/names.h"

#include <QSet>

#include <functional>

namespace akashi::packets {

CasingPackets::CasingPackets(const PlayerDirectory &f_players) :
    m_players(f_players)
{}

void CasingPackets::registerIn(PacketRegistry &f_registry)
{
    const QString l_owner = QStringLiteral("core");
    f_registry.registerHandler({ao2::HEADER_SETCASE, permission::user}, std::bind_front(&CasingPackets::setPreferences, this), l_owner);
    f_registry.registerHandler({ao2::HEADER_CASEA, permission::user}, std::bind_front(&CasingPackets::announceCase, this), l_owner);
}

void CasingPackets::setPreferences(const Packet &f_packet, ClientIdentity &f_identity) const
{
    const auto l_casing = ao2::CasingToServer::read(f_packet);
    if (l_casing && l_casing->roles.size() == 5) {
        f_identity.person().casing_preferences = l_casing->roles;
    }
}

void CasingPackets::announceCase(const Packet &f_packet, ClientIdentity &f_identity) const
{
    const auto l_case = ao2::CaseToServer::read(f_packet);
    if (!l_case || l_case->roles.size() != 5) {
        return;
    }

    static const QStringList s_roles = {"defense attorney", "prosecutor", "judge", "jurors", "stenographer"};
    QStringList l_needed_roles;
    for (int i = 0; i < 5; i++) {
        if (l_case->roles.at(i)) {
            l_needed_roles.append(s_roles.at(i));
        }
    }
    if (l_needed_roles.isEmpty()) {
        return;
    }

    const QString l_announcer = f_identity.oocName().isEmpty() ? f_identity.character() : f_identity.oocName();
    const QString l_alert = "=== Case Announcement ===\r\n" + l_announcer + " needs " + l_needed_roles.join(", ") +
                            " for " + (l_case->title.isEmpty() ? "a case" : l_case->title) + "!";
    const Packet l_packet = ao2::CaseToClient{.message = l_alert, .roles = l_case->roles}.write();

    const QSet<bool> l_needs(l_case->roles.begin(), l_case->roles.end());
    const QList<ClientPerson *> l_clients = m_players.clients();
    for (ClientPerson *l_client : l_clients) {
        const QList<bool> &l_preferences = l_client->casing_preferences;
        if (QSet<bool>(l_preferences.begin(), l_preferences.end()).intersects(l_needs)) {
            l_client->write(l_packet);
        }
    }
}

} // namespace akashi::packets
