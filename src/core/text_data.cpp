#include "core/text_data.h"

#include "akashi/logging_categories.h"
#include "settings/config_store.h"
#include "shared/files.h"

#include <QSettings>

namespace akashi {

static QHash<QString, QStringList> readDice(QSettings &f_settings)
{
    QHash<QString, QStringList> l_dice;
    const QStringList l_names = f_settings.childGroups();
    for (const QString &l_name : l_names) {
        f_settings.beginGroup(l_name);
        const int l_max = f_settings.value("max").toInt();
        QStringList l_faces;
        for (int i = 1; i <= l_max; ++i) {
            const QString l_key = QString::number(i);
            if (!f_settings.contains(l_key)) {
                qCCritical(akashiServer).noquote() << "The dice" << l_name << "should have" << l_max << "faces, but number" << i << "is missing.";
                break;
            }
            l_faces.append(f_settings.value(l_key).toString());
        }
        l_dice.insert(l_name, l_faces);
        f_settings.endGroup();
    }
    return l_dice;
}

TextData TextData::read(ConfigStore &f_config)
{
    const auto l_lines = [&](const QString &f_name) { return readLines(f_config.filePath(QStringLiteral("text/") + f_name)); };
    TextData l_data;
    l_data.dice_faces = readDice(*f_config.settings(QStringLiteral("dice")));
    l_data.magic_8ball = l_lines(QStringLiteral("8ball.txt"));
    l_data.praises = l_lines(QStringLiteral("praise.txt"));
    l_data.reprimands = l_lines(QStringLiteral("reprimands.txt"));
    l_data.gimps = l_lines(QStringLiteral("gimp.txt"));
    const QStringList l_patterns = l_lines(QStringLiteral("filter.txt"));
    for (const QString &l_pattern : l_patterns) {
        l_data.filters.append(QRegularExpression(l_pattern, QRegularExpression::CaseInsensitiveOption));
    }
    l_data.cdns = l_lines(QStringLiteral("cdns.txt"));
    if (l_data.cdns.isEmpty()) {
        l_data.cdns = QStringList{QStringLiteral("cdn.discord.com")};
    }
    return l_data;
}

} // namespace akashi
