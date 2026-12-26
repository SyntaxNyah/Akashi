#include "protocol/ao2/pair_groups.h"

#include "protocol/ao2/names.h"

#include <QJsonDocument>
#include <QJsonObject>

namespace ao2 {

static QString toText(const QJsonObject &f_object) { return QString::fromUtf8(QJsonDocument(f_object).toJson(QJsonDocument::Compact)); }

akashi::Packet PairInvitationToClient::write() const
{
    return akashi::Packet(QLatin1String(HEADER_PGI), {QString::number(player), name, layout, QString::number(members), QString::number(seconds), group});
}

akashi::Packet PairGroupToClient::write() const
{
    QStringList l_fields{layout, QString::number(admin), QString::number(focus), name};
    for (const int l_player : members) {
        l_fields.append(toText({{"uid", l_player}}));
    }
    for (const int l_player : invited) {
        l_fields.append(toText({{"uid", l_player}, {"pending", true}}));
    }
    return akashi::Packet(QLatin1String(HEADER_PG), l_fields);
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
            l_entry.insert("x", l_member.offset.section(QLatin1Char('&'), 0, 0).toInt());
            l_entry.insert("y", l_member.offset.section(QLatin1Char('&'), 1, 1).toInt());
            l_entry.insert("flip", l_member.is_flipped);
            l_entry.insert("look", l_member.look);
        }
        l_fields.append(toText(l_entry));
    }
    return akashi::Packet(QLatin1String(HEADER_PGS), l_fields);
}

} // namespace ao2
