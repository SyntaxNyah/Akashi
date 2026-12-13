#pragma once

// Server internals: this can change with any server build. A plugin that
// includes it lists "internals" in its plugin.json and is rebuilt with every
// server.

#include "akashi/area_rule.h"
#include "akashi_core_export.h"

#include <QHash>
#include <QList>
#include <QStringList>
#include <QVariantMap>
#include <QVector>

#include <optional>
#include <utility>

class QSettings;

namespace akashi {
namespace config {

// The key of an area in areas.json, like "0:Basement".
struct AreaSection
{
    int index = 0;
    QString name;
};
// Nothing for a key without a number in front, like "floors".
AKASHI_CORE_EXPORT std::optional<AreaSection> parseAreaSection(const QString &f_key);
// The keys of all areas in the file, sorted by their number.
AKASHI_CORE_EXPORT QStringList areaSections(const QSettings &f_settings);

// Song name to its category and duration, as loaded from music.json.
using MusicList = QHash<QString, std::pair<QString, int>>;

struct MusicCatalog
{
    MusicList songs;
    QStringList ordered;
};

// One rule as declared in areas.json; the action is looked up in the
// RuleRegistry when the declaration is applied, not when it is parsed.
struct RuleDeclaration
{
    QString event;
    RulePhase phase = RulePhase::Before;
    QString action;
    QVariantMap args;
};

struct AreaRulesConfig
{
    QHash<QString, QVector<RuleDeclaration>> floor_rules;
    // By section, as in "2:Courtroom".
    QHash<QString, QVector<RuleDeclaration>> area_rules;
};

// One standing offer as declared in a "grants" object: the key names a
// permission or an @group reference (expanded when applied), the value
// an audience - "everyone", "participants" or "role:<id>".
struct GrantDeclaration
{
    QString permission;
    QString audience;
};

struct AreaGrantsConfig
{
    QHash<QString, QVector<GrantDeclaration>> floor_grants;
    QHash<QString, QVector<GrantDeclaration>> area_grants;
};

AKASHI_CORE_EXPORT MusicCatalog loadMusicList(const QString &f_path);
// The name of the first floor a file describes, as a floor file has only one.
AKASHI_CORE_EXPORT std::optional<QString> floorNameIn(const QString &f_path);
AKASHI_CORE_EXPORT AreaRulesConfig loadAreaRules(const QString &f_path);
AKASHI_CORE_EXPORT AreaGrantsConfig loadAreaGrants(const QString &f_path);
AKASHI_CORE_EXPORT QStringList loadIpRangeBans(const QString &f_path);
AKASHI_CORE_EXPORT QList<quint32> loadBannedAsns(const QString &f_path);

} // namespace config
} // namespace akashi
