#include "protocol/ao2_format.h"

#include "protocol/ao2/names.h"

namespace akashi {

// In front of the number of a player.
static constexpr QLatin1Char PLAYER_MARK('@');

// One packet without its closing #%.
static Packet readOne(const QString &f_text)
{
    if (f_text.isEmpty() || f_text.at(0) == QLatin1Char('#') || f_text.contains(QLatin1Char('%'))) {
        return Packet();
    }
    QStringList l_fields = f_text.split(QLatin1Char('#'));
    int l_player = Packet::NO_PLAYER;
    if (l_fields.constFirst().startsWith(PLAYER_MARK)) {
        bool l_is_number = false;
        l_player = QStringView(l_fields.takeFirst()).mid(1).toInt(&l_is_number);
        if (!l_is_number || l_player < 0 || l_fields.isEmpty()) {
            return Packet();
        }
    }
    const QString l_header = l_fields.takeFirst();
    // The evidence list splits its values once more, at &, so its escaping has
    // to stay until then.
    if (l_header != QLatin1String(ao2::HEADER_LE)) {
        for (QString &l_field : l_fields) {
            l_field = Ao2Format::unescape(l_field);
        }
    }
    Packet l_packet(l_header, l_fields);
    l_packet.setPlayer(l_player);
    return l_packet;
}

QList<Packet> Ao2Format::read(const QString &f_text) const
{
    // Split on the whole ending and not on every %, so a stray % in a value
    // only spoils its own packet.
    QStringList l_parts = f_text.split(QStringLiteral("#%"));
    const QString l_rest = l_parts.takeLast();

    QList<Packet> l_packets;
    l_packets.reserve(l_parts.size() + 1);
    for (const QString &l_part : std::as_const(l_parts)) {
        l_packets.append(readOne(l_part));
    }
    // Text without an ending is no packet, but it was sent.
    if (!l_rest.isEmpty() || l_packets.isEmpty()) {
        l_packets.append(Packet());
    }
    return l_packets;
}

QString Ao2Format::write(const Packet &f_packet) const
{
    if (f_packet.isNull()) {
        return QString();
    }
    QString l_start = f_packet.header();
    if (f_packet.player() != Packet::NO_PLAYER) {
        l_start = PLAYER_MARK + QString::number(f_packet.player()) + QLatin1Char('#') + l_start;
    }
    // Without values it is "CHECK#%". "CHECK##%" would carry one empty value.
    if (f_packet.fieldCount() == 0) {
        return l_start + QStringLiteral("#%");
    }
    const bool l_is_evidence = f_packet.header() == QLatin1String(ao2::HEADER_LE);
    QStringList l_fields = f_packet.fields();
    for (QString &l_field : l_fields) {
        l_field = escape(l_field, l_is_evidence);
    }
    return l_start + QLatin1Char('#') + l_fields.join(QLatin1Char('#')) + QStringLiteral("#%");
}

QString Ao2Format::escape(const QString &f_text, bool f_keep_ampersand)
{
    QString l_text = f_text;
    l_text.replace(QLatin1String("#"), QLatin1String("<num>"));
    l_text.replace(QLatin1String("%"), QLatin1String("<percent>"));
    l_text.replace(QLatin1String("$"), QLatin1String("<dollar>"));
    if (!f_keep_ampersand) {
        l_text.replace(QLatin1String("&"), QLatin1String("<and>"));
    }
    return l_text;
}

QString Ao2Format::unescape(const QString &f_text)
{
    QString l_text = f_text;
    l_text.replace(QLatin1String("<num>"), QLatin1String("#"));
    l_text.replace(QLatin1String("<percent>"), QLatin1String("%"));
    l_text.replace(QLatin1String("<dollar>"), QLatin1String("$"));
    l_text.replace(QLatin1String("<and>"), QLatin1String("&"));
    return l_text;
}

} // namespace akashi
