#include "protocol/ao2/judge.h"

#include "ao2/values.h"
#include "protocol/ao2/names.h"

namespace ao2 {

std::optional<SplashToServer> SplashToServer::read(const akashi::Packet &f_packet)
{
    if (f_packet.fieldCount() < 1) {
        return std::nullopt;
    }
    SplashToServer l_packet;
    l_packet.splash = f_packet.field(0);
    if (f_packet.fieldCount() > 1) {
        l_packet.variant = f_packet.field(1);
    }
    return l_packet;
}

akashi::Packet SplashToServer::write() const
{
    QStringList l_fields = {splash};
    if (variant) {
        l_fields.append(*variant);
    }
    return akashi::Packet(QLatin1String(HEADER_RT), l_fields);
}

std::optional<SplashToClient> SplashToClient::read(const akashi::Packet &f_packet)
{
    if (f_packet.fieldCount() < 1) {
        return std::nullopt;
    }
    SplashToClient l_packet;
    l_packet.splash = f_packet.field(0);
    if (f_packet.fieldCount() > 1) {
        l_packet.variant = f_packet.field(1);
    }
    return l_packet;
}

akashi::Packet SplashToClient::write() const
{
    QStringList l_fields = {splash};
    if (variant) {
        l_fields.append(*variant);
    }
    return akashi::Packet(QLatin1String(HEADER_RT), l_fields);
}

std::optional<PenaltyToServer> PenaltyToServer::read(const akashi::Packet &f_packet)
{
    if (f_packet.fieldCount() < 2) {
        return std::nullopt;
    }
    PenaltyToServer l_packet;
    l_packet.bar = number(f_packet, 0, 0);
    l_packet.value = number(f_packet, 1, 0);
    return l_packet;
}

akashi::Packet PenaltyToServer::write() const
{
    return akashi::Packet(QLatin1String(HEADER_HP), {QString::number(bar), QString::number(value)});
}

std::optional<PenaltyToClient> PenaltyToClient::read(const akashi::Packet &f_packet)
{
    if (f_packet.fieldCount() < 2) {
        return std::nullopt;
    }
    PenaltyToClient l_packet;
    l_packet.bar = number(f_packet, 0, 0);
    l_packet.value = number(f_packet, 1, 0);
    return l_packet;
}

akashi::Packet PenaltyToClient::write() const
{
    return akashi::Packet(QLatin1String(HEADER_HP), {QString::number(bar), QString::number(value)});
}

std::optional<TimerToClient> TimerToClient::read(const akashi::Packet &f_packet)
{
    if (f_packet.fieldCount() < 2) {
        return std::nullopt;
    }
    TimerToClient l_packet;
    l_packet.timer = number(f_packet, 0, 0);
    l_packet.action = number(f_packet, 1, 0);
    if (f_packet.fieldCount() > 2) {
        l_packet.milliseconds = number(f_packet, 2, 0);
    }
    return l_packet;
}

akashi::Packet TimerToClient::write() const
{
    QStringList l_fields = {QString::number(timer), QString::number(action)};
    if (milliseconds) {
        l_fields.append(QString::number(*milliseconds));
    }
    return akashi::Packet(QLatin1String(HEADER_TI), l_fields);
}

} // namespace ao2
