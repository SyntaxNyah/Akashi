#pragma once

#include "akashi_core_export.h"

#include <QString>

class ServerSettings;

namespace akashi {
class ClientIdentity;
class Log;
class Packet;
class PacketRegistry;
class PlayerDirectory;
class RuleRegistry;
class ServiceRegistry;
class TextLogWriter;
}

namespace akashi::packets {

// Calls for a moderator.
class AKASHI_CORE_EXPORT ModcallPackets
{
  public:
    ModcallPackets(const ServerSettings &f_settings, const PlayerDirectory &f_players, Log &f_log, TextLogWriter &f_text_log, RuleRegistry &f_rules, ServiceRegistry *f_services);

    // It has to live as long as the packets are handled.
    void registerIn(PacketRegistry &f_registry);

  private:
    void call(const Packet &f_packet, ClientIdentity &f_identity) const;

    void record(const QString &f_reason, const ClientIdentity &f_identity) const;

    const ServerSettings &m_settings;
    const PlayerDirectory &m_players;
    Log &m_log;
    TextLogWriter &m_text_log;
    RuleRegistry &m_rules;
    ServiceRegistry *m_services;
};

} // namespace akashi::packets
