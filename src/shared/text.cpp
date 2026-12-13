#include "shared/text.h"

#include <QRegularExpression>

namespace akashi {

QStringList splitList(const QString &f_text, QChar f_separator)
{
    QStringList l_parts;
    const QStringList l_raw_parts = f_text.split(f_separator);
    for (const QString &l_raw_part : l_raw_parts) {
        const QString l_part = l_raw_part.trimmed();
        if (!l_part.isEmpty()) {
            l_parts.append(l_part);
        }
    }
    return l_parts;
}

static qint64 secondsIn(QChar f_unit)
{
    switch (f_unit.toLower().unicode()) {
    case 'y':
        return 365ll * 24 * 60 * 60;
    case 'w':
        return 7ll * 24 * 60 * 60;
    case 'd':
        return 24ll * 60 * 60;
    case 'h':
        return 60ll * 60;
    case 'm':
        return 60;
    default:
        return 1;
    }
}

std::optional<qint64> parseDuration(const QString &f_text)
{
    static const QRegularExpression s_shape(QStringLiteral("^(?:[0-9]+[ywdhms])+$"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression s_part(QStringLiteral("([0-9]+)([ywdhms])"), QRegularExpression::CaseInsensitiveOption);
    // Far beyond any real use, and small enough to add to any date.
    static const qint64 s_longest = 10000 * secondsIn(QLatin1Char('y'));

    const QString l_text = f_text.trimmed();
    if (!s_shape.match(l_text).hasMatch()) {
        return std::nullopt;
    }
    qint64 l_seconds = 0;
    auto l_parts = s_part.globalMatch(l_text);
    while (l_parts.hasNext()) {
        const auto l_part = l_parts.next();
        const qint64 l_unit = secondsIn(l_part.captured(2).at(0));
        bool l_is_number = false;
        const qint64 l_count = l_part.captured(1).toLongLong(&l_is_number);
        if (!l_is_number || l_count > (s_longest - l_seconds) / l_unit) {
            return std::nullopt;
        }
        l_seconds += l_count * l_unit;
    }
    return l_seconds;
}

} // namespace akashi
