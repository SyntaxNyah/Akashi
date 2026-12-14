#include "protocol/ao2/chat.h"

#include "ao2/values.h"
#include "protocol/ao2/names.h"

namespace ao2 {

std::optional<ChatToServer> ChatToServer::read(const akashi::Packet &f_packet)
{
    if (f_packet.fieldCount() < 2) {
        return std::nullopt;
    }
    ChatToServer l_packet;
    l_packet.name = f_packet.field(0);
    l_packet.message = f_packet.field(1);
    return l_packet;
}

akashi::Packet ChatToServer::write() const
{
    return akashi::Packet(QLatin1String(HEADER_CT), {name, message});
}

std::optional<CommandToServer> CommandToServer::read(const akashi::Packet &f_packet)
{
    if (f_packet.fieldCount() < 2) {
        return std::nullopt;
    }
    CommandToServer l_packet;
    l_packet.name = f_packet.field(0);
    l_packet.command = f_packet.field(1);
    l_packet.arguments = f_packet.fields().mid(2);
    return l_packet;
}

akashi::Packet CommandToServer::write() const
{
    return akashi::Packet(QLatin1String(HEADER_CMD), QStringList{name, command} + arguments);
}

std::optional<CommandListToServer> CommandListToServer::read(const akashi::Packet &)
{
    return CommandListToServer{};
}

akashi::Packet CommandListToServer::write() const
{
    return akashi::Packet(QLatin1String(HEADER_CML));
}

std::optional<CommandListToClient> CommandListToClient::read(const akashi::Packet &f_packet)
{
    return CommandListToClient{.commands = f_packet.fields()};
}

akashi::Packet CommandListToClient::write() const
{
    return akashi::Packet(QLatin1String(HEADER_CML), commands);
}

std::optional<SettingListToServer> SettingListToServer::read(const akashi::Packet &f_packet)
{
    return SettingListToServer{.page = f_packet.field(0)};
}

akashi::Packet SettingListToServer::write() const
{
    return akashi::Packet(QLatin1String(HEADER_STL), page.isEmpty() ? QStringList() : QStringList(page));
}

std::optional<SettingListToClient> SettingListToClient::read(const akashi::Packet &f_packet)
{
    return SettingListToClient{.page = f_packet.field(0), .settings = f_packet.fields().mid(1)};
}

akashi::Packet SettingListToClient::write() const
{
    return akashi::Packet(QLatin1String(HEADER_STL), QStringList(page) + settings);
}

std::optional<ChatToClient> ChatToClient::read(const akashi::Packet &f_packet)
{
    if (f_packet.fieldCount() < 2) {
        return std::nullopt;
    }
    ChatToClient l_packet;
    l_packet.name = f_packet.field(0);
    l_packet.message = f_packet.field(1);
    if (f_packet.fieldCount() > 2) {
        l_packet.from_server = f_packet.field(2) == QStringLiteral("1");
    }
    return l_packet;
}

akashi::Packet ChatToClient::write() const
{
    QStringList l_fields = {name, message};
    if (from_server) {
        l_fields.append(flag(*from_server));
    }
    return akashi::Packet(QLatin1String(HEADER_CT), l_fields);
}

std::optional<NoticeToClient> NoticeToClient::read(const akashi::Packet &f_packet)
{
    if (f_packet.fieldCount() < 1) {
        return std::nullopt;
    }
    NoticeToClient l_packet;
    l_packet.message = f_packet.field(0);
    return l_packet;
}

akashi::Packet NoticeToClient::write() const
{
    return akashi::Packet(QLatin1String(HEADER_BB), {message});
}

std::optional<PositionToClient> PositionToClient::read(const akashi::Packet &f_packet)
{
    if (f_packet.fieldCount() < 1) {
        return std::nullopt;
    }
    PositionToClient l_packet;
    l_packet.position = f_packet.field(0);
    return l_packet;
}

akashi::Packet PositionToClient::write() const
{
    return akashi::Packet(QLatin1String(HEADER_SP), {position});
}

std::optional<BackgroundToClient> BackgroundToClient::read(const akashi::Packet &f_packet)
{
    if (f_packet.fieldCount() < 1) {
        return std::nullopt;
    }
    BackgroundToClient l_packet;
    l_packet.background = f_packet.field(0);
    if (f_packet.fieldCount() > 1) {
        l_packet.position = f_packet.field(1);
    }
    return l_packet;
}

akashi::Packet BackgroundToClient::write() const
{
    QStringList l_fields = {background};
    if (position) {
        l_fields.append(*position);
    }
    return akashi::Packet(QLatin1String(HEADER_BN), l_fields);
}

std::optional<SubthemeToClient> SubthemeToClient::read(const akashi::Packet &f_packet)
{
    if (f_packet.fieldCount() < 1) {
        return std::nullopt;
    }
    SubthemeToClient l_packet;
    l_packet.name = f_packet.field(0);
    if (f_packet.fieldCount() > 1) {
        l_packet.reload = f_packet.field(1) == QStringLiteral("1");
    }
    return l_packet;
}

akashi::Packet SubthemeToClient::write() const
{
    QStringList l_fields = {name};
    if (reload) {
        l_fields.append(flag(*reload));
    }
    return akashi::Packet(QLatin1String(HEADER_ST), l_fields);
}

std::optional<AreaUpdateToClient> AreaUpdateToClient::read(const akashi::Packet &f_packet)
{
    if (f_packet.fieldCount() < 1) {
        return std::nullopt;
    }
    AreaUpdateToClient l_packet;
    l_packet.type = number(f_packet, 0, 0);
    l_packet.values = f_packet.fields().mid(1);
    return l_packet;
}

akashi::Packet AreaUpdateToClient::write() const
{
    return akashi::Packet(QLatin1String(HEADER_ARUP), QStringList{QString::number(type)} + values);
}

std::optional<AreaListToClient> AreaListToClient::read(const akashi::Packet &f_packet)
{
    AreaListToClient l_packet;
    l_packet.names = f_packet.fields();
    return l_packet;
}

akashi::Packet AreaListToClient::write() const
{
    return akashi::Packet(QLatin1String(HEADER_FA), names);
}

} // namespace ao2
