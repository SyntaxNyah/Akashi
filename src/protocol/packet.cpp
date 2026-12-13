#include "protocol/packet.h"

#include <QJsonDocument>

namespace akashi {

Packet::Packet(const QString &f_header, const QStringList &f_fields) :
    m_header(f_header),
    m_fields(f_fields)
{}

Packet Packet::fromObject(const QString &f_header, const QJsonObject &f_object)
{
    Packet l_packet(f_header);
    l_packet.m_object = f_object;
    return l_packet;
}

bool Packet::isNull() const
{
    return m_header.isEmpty();
}

QString Packet::header() const
{
    return m_header;
}

void Packet::setHeader(const QString &f_header)
{
    m_header = f_header;
}

int Packet::player() const
{
    return m_player;
}

void Packet::setPlayer(int f_player)
{
    m_player = f_player;
}

QStringList Packet::fields() const
{
    return m_fields;
}

QString Packet::field(int f_index) const
{
    return m_fields.value(f_index);
}

int Packet::fieldCount() const
{
    return m_fields.size();
}

void Packet::setField(int f_index, const QString &f_value)
{
    m_fields[f_index] = f_value;
}

void Packet::setFields(const QStringList &f_fields)
{
    m_fields = f_fields;
}

void Packet::appendField(const QString &f_value)
{
    m_fields.append(f_value);
}

QJsonObject Packet::object() const
{
    return m_object;
}

qsizetype Packet::contentSize() const
{
    qsizetype l_size = 0;
    for (const QString &l_field : m_fields) {
        l_size += l_field.size();
    }
    if (!m_object.isEmpty()) {
        l_size += QJsonDocument(m_object).toJson(QJsonDocument::Compact).size();
    }
    return l_size;
}

} // namespace akashi
