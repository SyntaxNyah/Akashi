#include "protocol/ao2/evidence.h"

#include "ao2/values.h"
#include "protocol/ao2/names.h"
#include "protocol/ao2_format.h"

namespace ao2 {

using akashi::Ao2Format;

QString Evidence::toValue() const
{
    return Ao2Format::escape(name) + QLatin1Char('&') + Ao2Format::escape(description) + QLatin1Char('&') + Ao2Format::escape(image);
}

Evidence Evidence::fromValue(const QString &f_value)
{
    const QStringList l_parts = f_value.split(QLatin1Char('&'));
    Evidence l_evidence;
    l_evidence.name = Ao2Format::unescape(l_parts.value(0));
    l_evidence.description = Ao2Format::unescape(l_parts.value(1));
    l_evidence.image = Ao2Format::unescape(l_parts.value(2));
    return l_evidence;
}

// Three values in a row, from the given position on.
static Evidence readEvidence(const akashi::Packet &f_packet, int f_first)
{
    Evidence l_evidence;
    l_evidence.name = f_packet.field(f_first);
    l_evidence.description = f_packet.field(f_first + 1);
    l_evidence.image = f_packet.field(f_first + 2);
    return l_evidence;
}

std::optional<EvidenceAddToServer> EvidenceAddToServer::read(const akashi::Packet &f_packet)
{
    if (f_packet.fieldCount() < 3) {
        return std::nullopt;
    }
    EvidenceAddToServer l_packet;
    l_packet.evidence = readEvidence(f_packet, 0);
    return l_packet;
}

akashi::Packet EvidenceAddToServer::write() const
{
    return akashi::Packet(QLatin1String(HEADER_PE), {evidence.name, evidence.description, evidence.image});
}

std::optional<EvidenceEditToServer> EvidenceEditToServer::read(const akashi::Packet &f_packet)
{
    if (f_packet.fieldCount() < 4) {
        return std::nullopt;
    }
    EvidenceEditToServer l_packet;
    l_packet.index = number(f_packet, 0, -1);
    l_packet.evidence = readEvidence(f_packet, 1);
    return l_packet;
}

akashi::Packet EvidenceEditToServer::write() const
{
    return akashi::Packet(QLatin1String(HEADER_EE), {QString::number(index), evidence.name, evidence.description, evidence.image});
}

std::optional<EvidenceDeleteToServer> EvidenceDeleteToServer::read(const akashi::Packet &f_packet)
{
    if (f_packet.fieldCount() < 1) {
        return std::nullopt;
    }
    EvidenceDeleteToServer l_packet;
    l_packet.index = number(f_packet, 0, -1);
    return l_packet;
}

akashi::Packet EvidenceDeleteToServer::write() const
{
    return akashi::Packet(QLatin1String(HEADER_DE), {QString::number(index)});
}

std::optional<EvidenceListToClient> EvidenceListToClient::read(const akashi::Packet &f_packet)
{
    EvidenceListToClient l_packet;
    for (const QString &l_value : f_packet.fields()) {
        l_packet.evidence.append(Evidence::fromValue(l_value));
    }
    return l_packet;
}

akashi::Packet EvidenceListToClient::write() const
{
    QStringList l_fields;
    for (const Evidence &l_evidence : evidence) {
        l_fields.append(l_evidence.toValue());
    }
    return akashi::Packet(QLatin1String(HEADER_LE), l_fields);
}

} // namespace ao2
