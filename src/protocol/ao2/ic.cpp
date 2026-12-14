#include "protocol/ao2/ic.h"

#include "protocol/ao2/names.h"

namespace ao2 {

// The values every message has. The groups follow in a fixed order, so where
// one starts depends only on the direction.
static const int BASE_SIZE = 15;

static void readBase(const QStringList &f_fields, IcMessage &f_message)
{
    f_message.desk_mod = f_fields.value(0);
    f_message.preanim = f_fields.value(1);
    f_message.char_name = f_fields.value(2);
    f_message.emote = f_fields.value(3);
    f_message.message_text = f_fields.value(4);
    f_message.side = f_fields.value(5);
    f_message.sfx_name = f_fields.value(6);
    f_message.emote_mod = f_fields.value(7).toInt();
    f_message.char_id = f_fields.value(8).toInt();
    f_message.sfx_delay = f_fields.value(9).toInt();
    f_message.objection_mod = f_fields.value(10);
    f_message.evidence = f_fields.value(11).toInt();
    f_message.flip = f_fields.value(12).toInt();
    f_message.realization = f_fields.value(13).toInt();
    f_message.text_color = f_fields.value(14).toInt();
}

// The partner's character, and who stands in front: "4^1".
static int readPair(const QString &f_value, IcMessage &f_message)
{
    const QStringList l_parts = f_value.split(QLatin1Char('^'));
    if (l_parts.size() > 1) {
        f_message.pair_front_back = QLatin1Char('^') + l_parts.at(1);
    }
    return l_parts.at(0).toInt();
}

// The effects and what follows them, which is the same in both directions.
static void readEnd(const QStringList &f_fields, int f_first, IcMessage &f_message)
{
    if (f_fields.size() >= f_first + 7) {
        f_message.has_effect_data = true;
        f_message.sfx_looping = f_fields.value(f_first).toInt();
        f_message.screenshake = f_fields.value(f_first + 1).toInt();
        f_message.frames_shake = f_fields.value(f_first + 2);
        f_message.frames_realization = f_fields.value(f_first + 3);
        f_message.frames_sfx = f_fields.value(f_first + 4);
        f_message.additive = f_fields.value(f_first + 5).toInt();
        f_message.effect = f_fields.value(f_first + 6);
    }
    if (f_fields.size() >= f_first + 8) {
        f_message.has_blips = true;
        f_message.blips = f_fields.value(f_first + 7);
    }
    if (f_fields.size() >= f_first + 9) {
        f_message.has_slide = true;
        f_message.slide = f_fields.value(f_first + 8);
    }
}

static QStringList writeBase(const IcMessage &f_message)
{
    return {
        f_message.desk_mod, f_message.preanim, f_message.char_name, f_message.emote, f_message.message_text,
        f_message.side, f_message.sfx_name, QString::number(f_message.emote_mod), QString::number(f_message.char_id),
        QString::number(f_message.sfx_delay), f_message.objection_mod, QString::number(f_message.evidence),
        QString::number(f_message.flip), QString::number(f_message.realization), QString::number(f_message.text_color)};
}

static QStringList writeEnd(const IcMessage &f_message)
{
    QStringList l_fields;
    if (f_message.has_effect_data) {
        l_fields << QString::number(f_message.sfx_looping) << QString::number(f_message.screenshake)
                 << f_message.frames_shake << f_message.frames_realization << f_message.frames_sfx
                 << QString::number(f_message.additive) << f_message.effect;
    }
    if (f_message.has_blips) {
        l_fields << f_message.blips;
    }
    if (f_message.has_slide) {
        l_fields << f_message.slide;
    }
    return l_fields;
}

std::optional<IcToServer> IcToServer::read(const akashi::Packet &f_packet)
{
    const QStringList l_fields = f_packet.fields();
    if (l_fields.size() < BASE_SIZE) {
        return std::nullopt;
    }
    IcToServer l_packet;
    readBase(l_fields, l_packet);
    if (l_fields.size() >= BASE_SIZE + 4) {
        l_packet.has_pair_data = true;
        l_packet.showname = l_fields.at(15);
        l_packet.pair_requested = readPair(l_fields.at(16), l_packet);
        l_packet.self_offset = l_fields.at(17);
        l_packet.immediate = l_fields.at(18).toInt();
    }
    readEnd(l_fields, BASE_SIZE + 4, l_packet);
    return l_packet;
}

akashi::Packet IcToServer::write() const
{
    QStringList l_fields = writeBase(*this);
    if (has_pair_data) {
        l_fields << showname << QString::number(pair_requested) + pair_front_back << self_offset << QString::number(immediate);
    }
    return akashi::Packet(QLatin1String(HEADER_MS), l_fields + writeEnd(*this));
}

std::optional<IcToClient> IcToClient::read(const akashi::Packet &f_packet)
{
    const QStringList l_fields = f_packet.fields();
    if (l_fields.size() < BASE_SIZE) {
        return std::nullopt;
    }
    IcToClient l_packet;
    readBase(l_fields, l_packet);
    if (l_fields.size() >= BASE_SIZE + 8) {
        l_packet.has_pair_data = true;
        l_packet.showname = l_fields.at(15);
        l_packet.other_char_id = readPair(l_fields.at(16), l_packet);
        l_packet.other_name = l_fields.at(17);
        l_packet.other_emote = l_fields.at(18);
        l_packet.self_offset = l_fields.at(19);
        l_packet.other_offset = l_fields.at(20);
        l_packet.other_flip = l_fields.at(21);
        l_packet.immediate = l_fields.at(22).toInt();
    }
    readEnd(l_fields, BASE_SIZE + 8, l_packet);
    return l_packet;
}

akashi::Packet IcToClient::write() const
{
    QStringList l_fields = writeBase(*this);
    if (has_pair_data) {
        l_fields << showname << QString::number(other_char_id) + pair_front_back << other_name << other_emote
                 << self_offset << other_offset << other_flip << QString::number(immediate);
    }
    return akashi::Packet(QLatin1String(HEADER_MS), l_fields + writeEnd(*this));
}

std::optional<MessageExtrasToServer> MessageExtrasToServer::read(const akashi::Packet &f_packet)
{
    return MessageExtrasToServer{.look = f_packet.field(0), .text_effects = f_packet.field(1)};
}

akashi::Packet MessageExtrasToServer::write() const
{
    return akashi::Packet(QLatin1String(HEADER_MEX), isRequest() ? QStringList() : QStringList{look, text_effects});
}

std::optional<MessageExtrasToClient> MessageExtrasToClient::read(const akashi::Packet &f_packet)
{
    return MessageExtrasToClient{.look = f_packet.field(0), .text_effects = f_packet.field(1), .partner_look = f_packet.field(2)};
}

akashi::Packet MessageExtrasToClient::write() const
{
    return akashi::Packet(QLatin1String(HEADER_MEX), {look, text_effects, partner_look});
}

} // namespace ao2
