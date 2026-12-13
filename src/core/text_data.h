#pragma once

#include <QHash>
#include <QList>
#include <QRegularExpression>
#include <QStringList>

namespace akashi {

class ConfigStore;

// The lists in config/text, and the dice.
struct TextData
{
    QHash<QString, QStringList> dice_faces;
    QStringList magic_8ball;
    QStringList praises;
    QStringList reprimands;
    QStringList gimps;
    QList<QRegularExpression> filters;
    QStringList cdns;

    static TextData read(ConfigStore &f_config);
};

} // namespace akashi
