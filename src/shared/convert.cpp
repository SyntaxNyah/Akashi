#include "shared/convert.h"

#include <QStringList>

namespace akashi {

std::optional<QVariant> convertValue(const QVariant &f_value, int f_type_id)
{
    bool l_fits = true;
    QVariant l_result;
    switch (f_type_id) {
    case QMetaType::Bool:
    {
        if (f_value.typeId() == QMetaType::Bool) {
            return f_value;
        }
        const QString l_text = f_value.toString().toLower();
        l_result = l_text == QStringLiteral("true") || l_text == QStringLiteral("1");
        l_fits = l_result.toBool() || l_text == QStringLiteral("false") || l_text == QStringLiteral("0");
        break;
    }
    case QMetaType::Int:
        l_result = f_value.toInt(&l_fits);
        break;
    case QMetaType::Double:
        l_result = f_value.toDouble(&l_fits);
        break;
    case QMetaType::QVariantList:
        l_fits = f_value.typeId() == QMetaType::QVariantList || f_value.typeId() == QMetaType::QStringList;
        l_result = f_value.toList();
        break;
    case QMetaType::QStringList:
        l_result = f_value.toStringList();
        break;
    default:
        l_result = f_value.toString();
        break;
    }
    return l_fits ? std::optional(l_result) : std::nullopt;
}

} // namespace akashi
