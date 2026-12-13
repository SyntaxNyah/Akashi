#pragma once

#include "protocol/export.h"

#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace akashi {

// One message taken apart: a name and its contents. AO2 packets carry a list
// of values read by position, JSON messages carry named values. A packet
// holds one or the other and never turns one into the other.
// A packet without a name stands for text that could not be read.
//
// A client that plays several players over one connection also needs to know
// which of them a packet is about. That is the player of the packet.
class PROTOCOL_EXPORT Packet
{
  public:
    Packet() = default;
    explicit Packet(const QString &f_header, const QStringList &f_fields = {});
    static Packet fromObject(const QString &f_header, const QJsonObject &f_object);

    bool isNull() const;
    QString header() const;
    void setHeader(const QString &f_header);

    // The number of the player that this is about, or NO_PLAYER when it is for
    // the whole connection.
    static constexpr int NO_PLAYER = -1;
    int player() const;
    void setPlayer(int f_player);

    // The AO2 contents.
    QStringList fields() const;
    QString field(int f_index) const;
    int fieldCount() const;
    void setField(int f_index, const QString &f_value);
    // Replaces every field, also with more or fewer than before. Plugins use
    // it to turn a packet into a longer variant of itself.
    void setFields(const QStringList &f_fields);
    void appendField(const QString &f_value);

    // The JSON contents. Nothing fills them yet.
    QJsonObject object() const;

    // How much text the contents carry.
    qsizetype contentSize() const;

    bool operator==(const Packet &f_other) const = default;

  private:
    QString m_header;
    QStringList m_fields;
    QJsonObject m_object;
    int m_player = NO_PLAYER;
};

} // namespace akashi
