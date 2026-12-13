#include "protocol/json_format.h"

#include <QDebug>

namespace akashi {

QList<Packet> JsonFormat::read(const QString &f_text) const
{
    Q_UNUSED(f_text)
    qWarning("JSON messages are not supported yet.");
    return {Packet()};
}

QString JsonFormat::write(const Packet &f_packet) const
{
    Q_UNUSED(f_packet)
    qWarning("JSON messages are not supported yet.");
    return QString();
}

} // namespace akashi
