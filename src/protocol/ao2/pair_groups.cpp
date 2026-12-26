#include "protocol/ao2/pair_groups.h"

#include "protocol/ao2/names.h"

#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>
#include <utility>

namespace ao2 {

static QString toText(const QJsonObject &f_object) { return QString::fromUtf8(QJsonDocument(f_object).toJson(QJsonDocument::Compact)); }

// 0 is how far to the side, 1 how far down.
static int partOf(const QString &f_offset, int f_part) { return f_offset.section(QLatin1Char('&'), f_part, f_part).toInt(); }

akashi::Packet PairInvitationToClient::write() const
{
    return akashi::Packet(QLatin1String(HEADER_PGI), {QString::number(player), name, layout, QString::number(members), QString::number(seconds), group});
}

akashi::Packet PairGroupToClient::write() const
{
    QStringList l_fields{layout, QString::number(admin), QString::number(focus), name};
    for (const Member &l_member : members) {
        QJsonObject l_entry{{"uid", l_member.player}};
        // Without them, somebody stands in the middle.
        for (const auto &[l_key, l_part] : {std::pair("x", 0), std::pair("y", 1)}) {
            if (const int l_value = partOf(l_member.offset, l_part)) {
                l_entry.insert(QLatin1String(l_key), l_value);
            }
        }
        if (l_member.is_flipped) {
            l_entry.insert("flip", true);
        }
        if (l_member.is_invited) {
            l_entry.insert("pending", true);
        }
        l_fields.append(toText(l_entry));
    }
    return akashi::Packet(QLatin1String(HEADER_PG), l_fields);
}

std::optional<PairPlaceToServer> PairPlaceToServer::read(const akashi::Packet &f_packet)
{
    const QStringList l_fields = f_packet.fields();
    if (l_fields.size() < 2) {
        return std::nullopt;
    }
    constexpr int l_farthest = 100;
    const auto l_part = [&](int f_part) { return QString::number(std::clamp(partOf(l_fields.at(0), f_part), -l_farthest, l_farthest)); };
    return PairPlaceToServer{.offset = l_part(0) + QLatin1Char('&') + l_part(1), .is_flipped = l_fields.at(1) == QLatin1String("1")};
}

akashi::Packet PairSceneToClient::write() const
{
    QStringList l_fields{layout, QString::number(focus), QString::number(speaker)};
    for (const Member &l_member : members) {
        QJsonObject l_entry{{"uid", l_member.player}};
        if (l_member.player != speaker) {
            l_entry.insert("name", l_member.name);
            l_entry.insert("emote", l_member.emote);
            l_entry.insert("pos", l_member.position);
            l_entry.insert("x", partOf(l_member.offset, 0));
            l_entry.insert("y", partOf(l_member.offset, 1));
            l_entry.insert("flip", l_member.is_flipped);
            l_entry.insert("look", l_member.look);
        }
        l_fields.append(toText(l_entry));
    }
    return akashi::Packet(QLatin1String(HEADER_PGS), l_fields);
}

} // namespace ao2
