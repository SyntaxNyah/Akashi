#include "world/world.h"

#include "akashi/logging_categories.h"
#include "akashi/permissions.h"
#include "shared/files.h"
#include "world/config_loading.h"
#include "world/jukebox.h"
#include "world/rule_registry.h"

#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QSettings>

#include <algorithm>
#include <utility>

namespace akashi {

World::World(RuleRegistry *f_rules,
             QSettings *f_areas_ini, QObject *parent) :
    QObject(parent),
    m_rules(f_rules),
    m_areas_ini(f_areas_ini)
{
}

QString World::serviceId() const
{
    return QStringLiteral("akashi.world");
}

ServiceVersion World::serviceVersion() const
{
    return {1, 0, 0};
}

// --- Access ---

Area *World::areaById(int f_area_id) const
{
    if (f_area_id >= 0 && f_area_id < m_areas.size()) {
        return m_areas[f_area_id];
    }
    return nullptr;
}

QString World::areaName(int f_area_id) const
{
    if (f_area_id >= 0 && f_area_id < m_area_names.size()) {
        return m_area_names.at(f_area_id);
    }
    return {};
}

const Floor *World::floorById(int f_floor_id) const
{
    if (f_floor_id >= 0 && f_floor_id < m_floors.size()) {
        return &m_floors[f_floor_id];
    }
    return nullptr;
}

Floor *World::floorById(int f_floor_id)
{
    if (f_floor_id >= 0 && f_floor_id < m_floors.size()) {
        return &m_floors[f_floor_id];
    }
    return nullptr;
}

const Floor *World::floorByName(const QString &f_name) const
{
    for (const Floor &l_floor : m_floors) {
        if (l_floor.name.compare(f_name, Qt::CaseInsensitive) == 0) {
            return &l_floor;
        }
    }
    return nullptr;
}

Floor *World::floorByName(const QString &f_name)
{
    for (Floor &l_floor : m_floors) {
        if (l_floor.name.compare(f_name, Qt::CaseInsensitive) == 0) {
            return &l_floor;
        }
    }
    return nullptr;
}

QStringList World::areaNamesAround(int f_area_id) const
{
    const Floor *l_floor = floorById(floorIdForArea(f_area_id));
    if (!l_floor) {
        return areaNames();
    }
    QStringList l_names;
    for (const int l_area_id : l_floor->area_ids) {
        l_names.append(areaName(l_area_id));
    }
    return l_names;
}

int World::floorIdForArea(int f_area_id) const
{
    if (f_area_id >= 0 && f_area_id < m_areas.size()) {
        return m_areas[f_area_id]->floorId();
    }
    return 0;
}

QStringList World::floorNames() const
{
    QStringList l_names;
    for (const Floor &l_floor : m_floors) {
        l_names.append(l_floor.name);
    }
    return l_names;
}

Area *World::areaFromConfig(const QString &f_file, const QString &f_section) const
{
    const auto l_found = std::find_if(m_areas.cbegin(), m_areas.cend(), [&](const Area *f_area) {
        return f_area->configPlace().section == f_section && f_area->configPlace().file == f_file;
    });
    return l_found == m_areas.cend() ? nullptr : *l_found;
}

QStringList World::configFiles() const
{
    QStringList l_files;
    for (const Area *l_area : m_areas) {
        const QString l_file = l_area->configPlace().file;
        if (!l_file.isEmpty() && !l_files.contains(l_file)) {
            l_files.append(l_file);
        }
    }
    return l_files;
}

// --- Building and config ---

Area *World::buildArea(int f_area_id, const QString &f_name, int f_floor_id, QSettings *f_settings, const QString &f_settings_group)
{
    Floor *l_floor = floorById(f_floor_id);
    int l_x_on_floor = l_floor->area_ids.size();
    l_floor->area_ids.append(f_area_id);

    // Floor files number their sections locally, so their group name is
    // not the area's global id.
    const QString l_group = f_settings_group.isEmpty() ? QString::number(f_area_id) + ":" + f_name : f_settings_group;
    Area *l_area = new Area(l_group, f_area_id, f_floor_id, l_x_on_floor, f_settings ? f_settings : m_areas_ini, this);
    m_areas.insert(f_area_id, l_area);
    l_area->jukebox()->setFloorCatalog(&m_default_floor);

    Q_EMIT areaBuilt(l_area);
    return l_area;
}

// What every floor enforces without any configuration. Most of it looks at the
// settings of the area.
void World::applyDefaultFloorRules(Floor &f_floor)
{
    const auto l_add = [&f_floor, this](const QStringList &f_actions, const QString &f_rule, const QVariantMap &f_settings = {}) {
        for (const QString &l_action : f_actions) {
            attach({{.action = l_action, .rule = f_rule, .settings = f_settings, .owner_id = QStringLiteral("core"), .function = {}}}, f_floor.rules);
        }
    };
    const QString l_message = QStringLiteral("message");
    const QVariantMap l_bypass{{QStringLiteral("bypass"), permission::area_cm}};
    const auto l_with = [&l_bypass](QVariantMap f_settings) { f_settings.insert(l_bypass); return f_settings; };

    const QStringList l_say{QStringLiteral("say_ic")};
    l_add(l_say, QStringLiteral("check_blankposting"));
    l_add(l_say, QStringLiteral("check_iniswap"));
    l_add(l_say, QStringLiteral("check_showname"));
    l_add(l_say, QStringLiteral("strip_shouts"));
    l_add(l_say, QStringLiteral("apply_medieval"));
    const QStringList l_music{QStringLiteral("play_music"), QStringLiteral("request_song")};
    l_add(l_music, QStringLiteral("check_setting"), l_with({{QStringLiteral("setting"), QStringLiteral("music_allowed")}, {l_message, QStringLiteral("Music is disabled in this area.")}}));
    l_add(l_music, QStringLiteral("check_free_play"), l_with({{l_message, QStringLiteral("Free music play is disabled in this area.")}}));
    l_add({QStringLiteral("play_ambience")}, QStringLiteral("check_free_play"), l_with({{l_message, QStringLiteral("Free ambience play is disabled in this area.")}}));
    l_add({QStringLiteral("add_evidence"), QStringLiteral("edit_evidence"), QStringLiteral("remove_evidence"), QStringLiteral("swap_evidence"), QStringLiteral("change_evidence_access")},
          QStringLiteral("check_evidence_access"));
    l_add({QStringLiteral("change_background"), QStringLiteral("change_background_side")}, QStringLiteral("check_background"));
    // Without a message, because the client just stays in its character list.
    l_add({QStringLiteral("change_character")}, QStringLiteral("check_character"), {{QStringLiteral("policy"), QStringLiteral("unique_per_area")}});
    l_add({QStringLiteral("show_splash")}, QStringLiteral("check_setting"), {{QStringLiteral("setting"), QStringLiteral("wtce_allowed")}, {l_message, QStringLiteral("WTCE animations have been disabled in this area.")}});
}

void World::attach(QVector<AreaRule> f_new, QVector<AreaRule> &f_rules) const
{
    for (AreaRule &l_rule : f_new) {
        l_rule.function = m_rules->build(l_rule.rule, l_rule.settings);
        f_rules.append(l_rule);
    }
}

void World::connectRules()
{
    const auto l_connect = [this](QVector<AreaRule> &f_rules) {
        for (AreaRule &l_rule : f_rules) {
            if (l_rule.function.index() == 0) {
                l_rule.function = m_rules->build(l_rule.rule, l_rule.settings);
            }
        }
    };
    for (Floor &l_floor : m_floors) {
        l_connect(l_floor.rules);
    }
    for (Area *l_area : std::as_const(m_areas)) {
        l_connect(l_area->rules());
    }
}

QVector<AreaRule> World::rulesFor(const Area &f_area, const ActionInfo &f_info) const
{
    QVector<AreaRule> l_result;
    QSet<QString> l_replaced;
    for (const AreaRule &l_rule : f_area.rules()) {
        if (l_rule.action == f_info.action) {
            l_replaced.insert(l_rule.rule);
            l_result.append(l_rule);
        }
    }
    if (const Floor *l_floor = floorById(f_area.floorId())) {
        for (const AreaRule &l_rule : l_floor->rules) {
            if (l_rule.action == f_info.action && !l_replaced.contains(l_rule.rule)) {
                l_result.append(l_rule);
            }
        }
    }
    l_result.removeIf([&f_info](const AreaRule &f_rule) { return !f_rule.appliesTo(f_info.values); });
    return l_result;
}

void World::buildFromConfig(const QString &f_rules_path)
{
    // Assembles the area list, reading an optional floor assignment per area.
    // Sections without a numeric prefix (like "floors") are not areas.
    const QStringList l_raw_names = config::areaSections(*m_areas_ini);

    QHash<QString, int> l_floor_name_to_id;
    QStringList l_area_floor_names;

    for (const QString &l_raw : l_raw_names) {
        m_area_names.append(config::parseAreaSection(l_raw)->name);

        m_areas_ini->beginGroup(l_raw);
        QString l_floor_name = m_areas_ini->value("floor", "Default").toString();
        m_areas_ini->endGroup();
        l_area_floor_names.append(l_floor_name);

        if (!l_floor_name_to_id.contains(l_floor_name)) {
            int l_id = l_floor_name_to_id.size();
            l_floor_name_to_id.insert(l_floor_name, l_id);
        }
    }

    m_floors.resize(l_floor_name_to_id.size());
    for (auto it = l_floor_name_to_id.constBegin(); it != l_floor_name_to_id.constEnd(); ++it) {
        m_floors[it.value()].id = it.value();
        m_floors[it.value()].name = it.key();
        m_floors[it.value()].config_name = it.key();
    }

    for (Floor &l_floor : m_floors) {
        applyDefaultFloorRules(l_floor);
    }

    for (int i = 0; i < m_area_names.size(); i++) {
        Area *l_area = buildArea(i, m_area_names[i], l_floor_name_to_id.value(l_area_floor_names[i], 0), m_areas_ini, l_raw_names[i]);
        l_area->setConfigPlace({f_rules_path, l_raw_names[i]});
    }

    // Rules declared in areas.json layer on top of the core defaults.
    applyConfigRules(f_rules_path);
}

void World::applyConfigRules(const QString &f_path)
{
    const auto l_is_from_file = [](const AreaRule &f_rule) { return f_rule.owner_id == QStringLiteral("config"); };
    for (Floor &l_floor : m_floors) {
        l_floor.rules.removeIf(l_is_from_file);
    }
    for (Area *l_area : std::as_const(m_areas)) {
        l_area->rules().removeIf(l_is_from_file);
    }

    const config::AreaRulesConfig l_config = config::loadAreaRules(f_path);
    for (auto it = l_config.floor_rules.constBegin(); it != l_config.floor_rules.constEnd(); ++it) {
        Floor *l_floor = nullptr;
        for (Floor &l_candidate : m_floors) {
            if ((l_candidate.config_name.isEmpty() ? l_candidate.name : l_candidate.config_name) == it.key())
                l_floor = &l_candidate;
        }
        if (!l_floor) {
            qCWarning(akashiConfig) << "areas.json declares rules for unknown floor" << it.key();
            continue;
        }
        attach(it.value(), l_floor->rules);
    }

    for (auto it = l_config.area_rules.constBegin(); it != l_config.area_rules.constEnd(); ++it) {
        Area *l_area = areaFromConfig(f_path, it.key());
        if (!l_area) {
            qCWarning(akashiConfig) << "areas.json declares rules for unknown area" << it.key();
            continue;
        }
        attach(it.value(), l_area->rules());
    }
    Q_EMIT rulesRead();
}

// --- Saving ---

// Only the rules that came from a file or from a command.
static QJsonObject rulesToJson(const QVector<AreaRule> &f_rules)
{
    QJsonObject l_result;
    for (const AreaRule &l_rule : f_rules) {
        if (l_rule.owner_id != QStringLiteral("config") && l_rule.owner_id != QStringLiteral("command")) {
            continue;
        }
        QJsonObject l_entry = QJsonObject::fromVariantMap(l_rule.settings);
        l_entry[QStringLiteral("rule")] = l_rule.rule;
        QJsonArray l_list = l_result[l_rule.action].toArray();
        l_list.append(l_entry);
        l_result[l_rule.action] = l_list;
    }
    return l_result;
}

static void putRules(QJsonObject &f_section, const QJsonObject &f_rules)
{
    if (f_rules.isEmpty()) {
        f_section.remove(QStringLiteral("rules"));
    }
    else {
        f_section[QStringLiteral("rules")] = f_rules;
    }
}

// Writes one area's settings and savable rules into its section, in the shape
// areas.json reads. What else the section holds, like its grants, stays.
static QJsonObject areaToJson(Area *f_area, const QString &f_floor_name, QJsonObject f_section)
{
    const auto l_bool = [](bool f_value) { return f_value ? QStringLiteral("true") : QStringLiteral("false"); };
    QJsonObject &l_entry = f_section;
    l_entry[QStringLiteral("floor")] = f_floor_name;
    l_entry[QStringLiteral("background")] = f_area->background();
    l_entry[QStringLiteral("bg_locked")] = l_bool(f_area->isBgLocked());
    l_entry[QStringLiteral("protected_area")] = l_bool(f_area->isProtected());
    l_entry[QStringLiteral("iniswap_allowed")] = l_bool(f_area->isIniswapAllowed());
    l_entry[QStringLiteral("evidence_mod")] = EvidenceStore::nameOf(f_area->evidenceAccess());
    l_entry[QStringLiteral("blankposting_allowed")] = l_bool(f_area->isBlankpostingAllowed());
    l_entry[QStringLiteral("force_immediate")] = l_bool(f_area->forceImmediate());
    l_entry[QStringLiteral("toggle_music")] = l_bool(f_area->isMusicAllowed());
    l_entry[QStringLiteral("shownames_allowed")] = l_bool(f_area->isShownameAllowed());
    l_entry[QStringLiteral("ignore_bglist")] = l_bool(f_area->ignoreBgList());
    l_entry[QStringLiteral("jukebox_enabled")] = l_bool(f_area->isJukeboxEnabled());
    l_entry[QStringLiteral("playcmd_enabled")] = l_bool(f_area->isPlayEnabled());
    l_entry[QStringLiteral("wtce_enabled")] = l_bool(f_area->isWtceAllowed());
    l_entry[QStringLiteral("shouts_enabled")] = l_bool(f_area->isShoutAllowed());
    l_entry[QStringLiteral("medieval_mode")] = l_bool(f_area->isMedievalMode());
    l_entry.remove(QStringLiteral("area_message"));
    l_entry.remove(QStringLiteral("send_area_message_on_join"));
    if (!f_area->areaMessage().isEmpty()) {
        l_entry[QStringLiteral("area_message")] = f_area->areaMessage();
        l_entry[QStringLiteral("send_area_message_on_join")] = l_bool(f_area->sendAreaMessageOnJoin());
    }
    putRules(l_entry, rulesToJson(f_area->rules()));
    return l_entry;
}

namespace {

// The content of the config files as they are right now. Saving starts from
// it, so that what the server does not manage itself is not lost.
class ConfigFiles
{
  public:
    // False when a file is there but cannot be read: writing over it would
    // throw away whatever somebody was editing.
    bool read(const QString &f_path)
    {
        if (f_path.isEmpty() || m_files.contains(f_path) || !QFile::exists(f_path)) {
            return true;
        }
        const std::optional<QJsonObject> l_content = readJsonObject(f_path, QStringLiteral("areas"));
        if (l_content) {
            m_files.insert(f_path, *l_content);
        }
        return l_content.has_value();
    }
    QJsonObject file(const QString &f_path) const { return m_files.value(f_path); }
    QJsonObject area(const Area *f_area) const { return file(f_area->configPlace().file).value(f_area->configPlace().section).toObject(); }
    // A floor has no file of its own in mind: whichever its areas came from.
    QJsonObject floor(const Floor &f_floor, const QVector<Area *> &f_areas) const
    {
        for (int l_area_id : f_floor.area_ids) {
            const QJsonObject l_floors = file(f_areas[l_area_id]->configPlace().file).value(QStringLiteral("floors")).toObject();
            if (l_floors.contains(f_floor.config_name)) {
                return l_floors.value(f_floor.config_name).toObject();
            }
        }
        return {};
    }

  private:
    QHash<QString, QJsonObject> m_files;
};

} // namespace

std::optional<QString> World::save(const QString &f_path)
{
    ConfigFiles l_files;
    const QStringList l_paths = configFiles() + QStringList{f_path};
    for (const QString &l_path : l_paths) {
        if (!l_files.read(l_path)) {
            return l_path + QStringLiteral(" cannot be read; fix it first, or saving would overwrite it.");
        }
    }

    QJsonObject l_root = l_files.file(f_path);
    const QStringList l_old_keys = l_root.keys();
    for (const QString &l_key : l_old_keys) {
        if (config::parseAreaSection(l_key)) {
            l_root.remove(l_key);
        }
    }

    QJsonObject l_floors;
    for (const Floor &l_floor : std::as_const(m_floors)) {
        QJsonObject l_entry = l_files.floor(l_floor, m_areas);
        putRules(l_entry, rulesToJson(l_floor.rules));
        if (!l_entry.isEmpty()) {
            l_floors[l_floor.name] = l_entry;
        }
    }
    if (l_floors.isEmpty()) {
        l_root.remove(QStringLiteral("floors"));
    }
    else {
        l_root[QStringLiteral("floors")] = l_floors;
    }

    const auto l_section = [this](int f_area_id) { return QString::number(f_area_id) + ":" + m_area_names[f_area_id]; };
    for (int i = 0; i < m_areas.size(); ++i) {
        l_root[l_section(i)] = areaToJson(m_areas[i], floorById(m_areas[i]->floorId())->name, l_files.area(m_areas[i]));
    }

    if (auto l_error = writeFile(f_path, QJsonDocument(l_root).toJson(QJsonDocument::Indented))) {
        return l_error;
    }
    // From here on this file has everything, under the current names.
    for (int i = 0; i < m_areas.size(); ++i) {
        m_areas[i]->setConfigPlace({f_path, l_section(i)});
    }
    for (Floor &l_floor : m_floors) {
        l_floor.config_name = l_floor.name;
    }
    return std::nullopt;
}

std::optional<QString> World::saveFloor(int f_floor_id, const QString &f_path)
{
    const Floor *l_floor = floorById(f_floor_id);
    if (!l_floor) {
        return QStringLiteral("There is no floor with that ID.");
    }

    ConfigFiles l_files;
    const QStringList l_paths = configFiles();
    for (const QString &l_path : l_paths) {
        if (!l_files.read(l_path)) {
            return l_path + QStringLiteral(" cannot be read; fix it first, or parts of the floor would be missing.");
        }
    }

    QJsonObject l_root;
    QJsonObject l_floors;
    QJsonObject l_floor_entry = l_files.floor(*l_floor, m_areas);
    putRules(l_floor_entry, rulesToJson(l_floor->rules));
    l_floors[l_floor->name] = l_floor_entry;
    l_root[QStringLiteral("floors")] = l_floors;

    // Sections are numbered locally: the floor file stands on its own.
    for (int l_x = 0; l_x < l_floor->area_ids.size(); ++l_x) {
        const int l_area_id = l_floor->area_ids[l_x];
        l_root[QString::number(l_x) + ":" + m_area_names[l_area_id]] = areaToJson(m_areas[l_area_id], l_floor->name, l_files.area(m_areas[l_area_id]));
    }

    return writeFile(f_path, QJsonDocument(l_root).toJson(QJsonDocument::Indented));
}

// --- Reshaping ---

int World::createArea(const QString &f_name, int f_floor_id)
{
    const QString l_name = f_name.trimmed();
    if (l_name.isEmpty() || !floorById(f_floor_id)) {
        return -1;
    }
    const int l_area_id = m_areas.size();
    m_area_names.append(l_name);
    buildArea(l_area_id, l_name, f_floor_id);
    return l_area_id;
}

int World::createFloor(const QString &f_name)
{
    const QString l_name = f_name.trimmed();
    if (l_name.isEmpty() || floorByName(l_name)) {
        return -1;
    }
    Floor l_floor;
    l_floor.id = m_floors.size();
    l_floor.name = l_name;
    m_floors.append(l_floor);
    applyDefaultFloorRules(m_floors.last());
    // A floor without an area cannot be entered.
    createArea(QStringLiteral("Unnamed Area"), l_floor.id);
    return l_floor.id;
}

bool World::renameArea(int f_area_id, const QString &f_name)
{
    const QString l_name = f_name.trimmed();
    Area *l_area = areaById(f_area_id);
    if (!l_area || l_name.isEmpty()) {
        return false;
    }
    m_area_names[f_area_id] = l_name;
    l_area->setName(l_name);
    return true;
}

bool World::renameFloor(int f_floor_id, const QString &f_name)
{
    const QString l_name = f_name.trimmed();
    Floor *l_floor = floorById(f_floor_id);
    if (!l_floor || l_name.isEmpty() || floorByName(l_name)) {
        return false;
    }
    l_floor->name = l_name;
    return true;
}

QVector<int> World::compactAreas(QVector<int> f_removed_ids)
{
    std::sort(f_removed_ids.begin(), f_removed_ids.end(), [](int a, int b) { return a > b; });

    // Where every old id lands after the removal.
    QVector<int> l_mapping(m_areas.size());
    for (int l_old = 0; l_old < l_mapping.size(); ++l_old) {
        int l_shift = 0;
        bool l_removed = false;
        for (int l_id : std::as_const(f_removed_ids)) {
            if (l_old == l_id) {
                l_removed = true;
            }
            else if (l_id < l_old) {
                ++l_shift;
            }
        }
        l_mapping[l_old] = l_removed ? -1 : l_old - l_shift;
    }

    for (int l_id : std::as_const(f_removed_ids)) {
        Area *l_area = m_areas[l_id];
        Q_EMIT areaAboutToBeRemoved(l_area);
        m_areas.removeAt(l_id);
        m_area_names.removeAt(l_id);
        l_area->deleteLater();
    }

    // Rebuild the floors' area lists and each area's identity in one sweep.
    for (Floor &l_floor : m_floors) {
        QVector<int> l_survivors;
        for (int l_old : std::as_const(l_floor.area_ids)) {
            if (l_mapping[l_old] >= 0)
                l_survivors.append(l_mapping[l_old]);
        }
        l_floor.area_ids = l_survivors;
        for (int l_x = 0; l_x < l_survivors.size(); ++l_x) {
            m_areas[l_survivors[l_x]]->renumber(l_survivors[l_x], l_floor.id, l_x);
        }
    }
    return l_mapping;
}

std::optional<QString> World::removeArea(int f_area_id, QVector<int> &f_mapping)
{
    Area *l_area = areaById(f_area_id);
    if (!l_area) {
        return QStringLiteral("There is no area with that ID.");
    }
    if (l_area->playerCount() > 0) {
        return QStringLiteral("That area is not empty.");
    }
    Floor *l_floor = floorById(l_area->floorId());
    if (l_floor->area_ids.size() <= 1) {
        return QStringLiteral("A floor needs at least one area; remove the floor instead.");
    }
    f_mapping = compactAreas({f_area_id});
    return std::nullopt;
}

std::optional<QString> World::removeFloor(int f_floor_id, QVector<int> &f_mapping)
{
    Floor *l_floor = floorById(f_floor_id);
    if (!l_floor) {
        return QStringLiteral("There is no floor with that ID.");
    }
    if (m_floors.size() <= 1) {
        return QStringLiteral("The last floor cannot be removed.");
    }
    for (int l_area_id : std::as_const(l_floor->area_ids)) {
        if (m_areas[l_area_id]->playerCount() > 0) {
            return QStringLiteral("Not every area on that floor is empty.");
        }
    }

    f_mapping = compactAreas(l_floor->area_ids);
    m_floors.removeAt(f_floor_id);
    for (int i = f_floor_id; i < m_floors.size(); ++i) {
        m_floors[i].id = i;
    }
    // Areas on the shifted floors take their floor's new id.
    for (Floor &l_survivor : m_floors) {
        for (int l_x = 0; l_x < l_survivor.area_ids.size(); ++l_x) {
            m_areas[l_survivor.area_ids[l_x]]->renumber(l_survivor.area_ids[l_x], l_survivor.id, l_x);
        }
    }
    return std::nullopt;
}

std::optional<QString> World::loadFloorFile(const QString &f_name, const QString &f_path,
                                            int &f_floor_id, QVector<int> &f_mapping)
{
    // Rules come from the raw file; settings go through the same QSettings
    // path the startup loader uses.
    const config::AreaRulesConfig l_rule_config = config::loadAreaRules(f_path);
    QSettings l_file_settings(f_path, m_areas_ini->format());
    const QStringList l_raw_names = config::areaSections(l_file_settings);
    if (l_raw_names.isEmpty()) {
        return QStringLiteral("The floor file defines no areas.");
    }

    // A floor of the same name is replaced; an unknown one is created.
    f_floor_id = -1;
    for (const Floor &l_floor : std::as_const(m_floors)) {
        if (l_floor.name.compare(f_name, Qt::CaseInsensitive) == 0) {
            f_floor_id = l_floor.id;
        }
    }

    if (f_floor_id >= 0) {
        f_mapping = compactAreas(m_floors[f_floor_id].area_ids);
        m_floors[f_floor_id].rules.clear();
        applyDefaultFloorRules(m_floors[f_floor_id]);
    }
    else {
        Floor l_floor;
        l_floor.id = m_floors.size();
        l_floor.name = f_name;
        m_floors.append(l_floor);
        f_floor_id = l_floor.id;
        applyDefaultFloorRules(m_floors[f_floor_id]);
        f_mapping.clear();
    }

    // Those of the file come after the usual ones.
    m_floors[f_floor_id].config_name = config::floorNameIn(f_path).value_or(f_name);
    for (auto it = l_rule_config.floor_rules.constBegin(); it != l_rule_config.floor_rules.constEnd(); ++it) {
        attach(it.value(), m_floors[f_floor_id].rules);
    }

    for (const QString &l_raw : l_raw_names) {
        const config::AreaSection l_section = *config::parseAreaSection(l_raw);
        const int l_area_id = m_areas.size();
        m_area_names.append(l_section.name);
        Area *l_area = buildArea(l_area_id, l_section.name, f_floor_id, &l_file_settings, l_raw);
        l_area->setConfigPlace({f_path, l_raw});
        attach(l_rule_config.area_rules.value(l_raw), l_area->rules());
    }
    Q_EMIT rulesRead();
    return std::nullopt;
}

void World::rebuild(const QString &f_rules_path)
{
    for (Area *l_area : std::as_const(m_areas)) {
        Q_EMIT areaAboutToBeRemoved(l_area);
        l_area->deleteLater();
    }
    m_areas.clear();
    m_area_names.clear();
    m_floors.clear();

    buildFromConfig(f_rules_path);
}

} // namespace akashi
