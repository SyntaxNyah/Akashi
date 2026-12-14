#pragma once

#include "akashi_core_export.h"

class ServerSettings;

namespace akashi {
class AuthenticatorRegistry;
class ClientIdentity;
class ClientLogin;
class CoreModerationService;
class Packet;
class PacketRegistry;
class PlayerDirectory;
}

namespace akashi::packets {

// The buttons for moderators of a client: kick, ban and login.
class AKASHI_CORE_EXPORT ModerationPackets
{
  public:
    ModerationPackets(const ServerSettings &f_settings, const PlayerDirectory &f_players, const AuthenticatorRegistry &f_authenticators, CoreModerationService &f_moderation, const ClientLogin &f_login);

    // It has to live as long as the packets are handled.
    void registerIn(PacketRegistry &f_registry);

  private:
    void kickOrBan(const Packet &f_packet, ClientIdentity &f_identity) const;
    void logIn(const Packet &f_packet, ClientIdentity &f_identity) const;

    const ServerSettings &m_settings;
    const PlayerDirectory &m_players;
    const AuthenticatorRegistry &m_authenticators;
    CoreModerationService &m_moderation;
    const ClientLogin &m_login;
};

} // namespace akashi::packets
