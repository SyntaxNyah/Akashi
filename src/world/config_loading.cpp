#include "world/config_loading.h"

#include "akashi/logging_categories.h"
#include "shared/files.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>

#include <algorithm>

namespace akashi {
namespace config {

std::optional<AreaSection> parseAreaSection(const QString &f_key)
{
    bool l_is_area = false;
    const int l_index = f_key.section(QLatin1Char(':'), 0, 0).toInt(&l_is_area);
    if (!l_is_area) {
        return std::nullopt;
    }
    return AreaSection{l_index, f_key.section(QLatin1Char(':'), 1)};
}

QStringList areaSections(const QSettings &f_settings)
{
    QStringList l_keys = f_settings.childGroups();
    l_keys.removeIf([](const QString &f_key) { return !parseAreaSection(f_key); });
    std::stable_sort(l_keys.begin(), l_keys.end(), [](const QString &f_first, const QString &f_second) {
        return parseAreaSection(f_first)->index < parseAreaSection(f_second)->index;
    });
    return l_keys;
}

// Reads the part named f_part, "rules" or "grants", of every floor and every
// area in the file.
template <typename Declaration>
static void loadAreaParts(const QString &f_path, const QString &f_part, QVector<Declaration> (*f_parse)(const QJsonObject &),
                          QHash<QString, QVector<Declaration>> &f_floors, QHash<QString, QVector<Declaration>> &f_areas)
{
    const std::optional<QJsonObject> l_root = readJsonObject(f_path, QStringLiteral("area ") + f_part);
    if (!l_root) {
        return;
    }
    const auto l_read = [&](const QJsonValue &f_section) {
        return f_parse(f_section.toObject().value(f_part).toObject());
    };

    const QJsonObject l_floors = l_root->value(QStringLiteral("floors")).toObject();
    for (auto it = l_floors.begin(); it != l_floors.end(); ++it) {
        const QVector<Declaration> l_found = l_read(it.value());
        if (!l_found.isEmpty()) {
            f_floors.insert(it.key(), l_found);
        }
    }
    for (auto it = l_root->begin(); it != l_root->end(); ++it) {
        const QVector<Declaration> l_found = parseAreaSection(it.key()) ? l_read(it.value()) : QVector<Declaration>();
        if (!l_found.isEmpty()) {
            f_areas.insert(it.key(), l_found);
        }
    }
}

MusicCatalog loadMusicList(const QString &f_path)
{
    MusicCatalog l_catalog;
    const std::optional<QJsonDocument> l_document = readJson(f_path, QStringLiteral("music list"), IfMissing::Warn);
    if (!l_document) {
        return l_catalog;
    }

    const QJsonArray l_root = l_document->array();
    for (int i = 0; i < l_root.size(); i++) {
        QJsonObject l_child = l_root.at(i).toObject();

        QString l_category = l_child["category"].toString();
        if (!l_category.isEmpty()) {
            l_catalog.songs.insert(l_category, {l_category, 0});
            l_catalog.ordered.append(l_category);
        }
        else {
            qCWarning(akashiConfig) << "Category name not set. This may cause the musiclist to be displayed incorrectly.";
        }

        QJsonArray l_songs = l_child["songs"].toArray();
        for (int j = 0; j < l_songs.size(); j++) {
            QJsonObject l_song = l_songs.at(j).toObject();
            QString l_name = l_song["name"].toString();
            QString l_real = l_song["realname"].toString();
            if (l_real.isEmpty()) {
                l_real = l_name;
            }
            int l_duration = l_song["length"].toVariant().toInt();
            l_catalog.songs.insert(l_name, {l_real, l_duration});
            l_catalog.ordered.append(l_name);
        }
    }
    return l_catalog;
}

// Reads one "rules" object: the list of rules for every action or event. Every
// key of a rule besides "rule" is one of its settings.
static QVector<AreaRule> parseRules(const QJsonObject &f_rules)
{
    QVector<AreaRule> l_result;
    for (auto it = f_rules.begin(); it != f_rules.end(); ++it) {
        if (!it.value().isArray()) {
            qCWarning(akashiConfig) << "The rules for" << it.key() << "are not a list and were skipped.";
            continue;
        }
        const QJsonArray l_list = it.value().toArray();
        for (const QJsonValue &l_value : l_list) {
            QVariantMap l_settings = l_value.toObject().toVariantMap();
            const QString l_name = l_settings.take(QStringLiteral("rule")).toString();
            if (l_name.isEmpty()) {
                qCWarning(akashiConfig) << "A rule for" << it.key() << "has no name and was skipped.";
                continue;
            }
            l_result.append({.action = it.key(), .rule = l_name, .settings = l_settings, .owner_id = QStringLiteral("config"), .function = {}});
        }
    }
    return l_result;
}

std::optional<QString> floorNameIn(const QString &f_path)
{
    const std::optional<QJsonObject> l_root = readJsonObject(f_path, QStringLiteral("floor"));
    const QStringList l_names = l_root ? l_root->value(QStringLiteral("floors")).toObject().keys() : QStringList();
    return l_names.isEmpty() ? std::nullopt : std::optional(l_names.first());
}

AreaRulesConfig loadAreaRules(const QString &f_path)
{
    AreaRulesConfig l_config;
    loadAreaParts(f_path, QStringLiteral("rules"), parseRules, l_config.floor_rules, l_config.area_rules);
    return l_config;
}

// Reads one "grants" object: permission (or @group) to its audience, or
// to an array of audiences.
static QVector<GrantDeclaration> parseGrants(const QJsonObject &f_grants)
{
    QVector<GrantDeclaration> l_result;
    for (auto it = f_grants.begin(); it != f_grants.end(); ++it) {
        QStringList l_audiences;
        if (it.value().isArray()) {
            const QJsonArray l_array = it.value().toArray();
            for (const QJsonValue &l_value : l_array) {
                l_audiences.append(l_value.toString());
            }
        }
        else {
            l_audiences.append(it.value().toString());
        }
        for (const QString &l_audience : std::as_const(l_audiences)) {
            if (l_audience.isEmpty()) {
                qCWarning(akashiConfig) << "A grant of" << it.key() << "names no audience and was skipped.";
                continue;
            }
            l_result.append({it.key(), l_audience});
        }
    }
    return l_result;
}

AreaGrantsConfig loadAreaGrants(const QString &f_path)
{
    AreaGrantsConfig l_config;
    loadAreaParts(f_path, QStringLiteral("grants"), parseGrants, l_config.floor_grants, l_config.area_grants);
    return l_config;
}

QStringList loadIpRangeBans(const QString &f_path)
{
    const std::optional<QJsonObject> l_root = readJsonObject(f_path, QStringLiteral("IP range bans"));
    QStringList l_bans = l_root ? l_root->value(QStringLiteral("ip_range")).toVariant().toStringList() : QStringList();
    l_bans.removeDuplicates();
    return l_bans;
}

QList<quint32> loadBannedAsns(const QString &f_path)
{
    QList<quint32> l_asns;
    const std::optional<QJsonObject> l_root = readJsonObject(f_path, QStringLiteral("banned ASNs"));
    const QStringList l_texts = l_root ? l_root->value(QStringLiteral("asn")).toVariant().toStringList() : QStringList();
    for (const QString &l_text : l_texts) {
        bool l_ok;
        const quint32 l_asn = l_text.toUInt(&l_ok);
        if (!l_ok) {
            qCWarning(akashiConfig) << "Ignoring banned ASN entry that is not a number:" << l_text;
            continue;
        }
        l_asns.append(l_asn);
    }
    return l_asns;
}

} // namespace config
} // namespace akashi
