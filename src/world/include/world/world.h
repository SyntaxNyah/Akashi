#pragma once

// Server internals: this can change with any server build. A plugin that
// includes it lists "internals" in its plugin.json and is rebuilt with every
// server.

#include "akashi/service.h"
#include "akashi_core_export.h"
#include "world/area.h"
#include "world/floor.h"

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVector>

#include <optional>

class QSettings;

namespace akashi {

class RuleRegistry;

// The map itself: every floor and area, how they are built from config,
// saved back to it, and reshaped at runtime. Purely structural - clients,
// packets and area-update broadcasts are the server's business; it listens
// to areaBuilt() and applies the id mappings the reshaping methods return.
// Registered as "akashi.world" so plugins can read and tune area state.
class AKASHI_CORE_EXPORT World : public QObject, public Service
{
    Q_OBJECT

  public:
    World(RuleRegistry *f_rules,
          QSettings *f_areas_ini, QObject *parent = nullptr);

    QString serviceId() const override;
    ServiceVersion serviceVersion() const override;

    // --- Access ---

    const QVector<Area *> &areas() const { return m_areas; }
    int areaCount() const { return m_areas.size(); }
    Area *areaById(int f_area_id) const;
    QString areaName(int f_area_id) const;
    QStringList areaNames() const { return m_area_names; }
    // Only those on the floor of this area.
    QStringList areaNamesAround(int f_area_id) const;

    QVector<Floor> &floors() { return m_floors; }
    int floorCount() const { return m_floors.size(); }
    const Floor *floorById(int f_floor_id) const;
    Floor *floorById(int f_floor_id);
    const Floor *floorByName(const QString &f_name) const;
    Floor *floorByName(const QString &f_name);
    int floorIdForArea(int f_area_id) const;

    // The area whose settings are in this section of this file, or null.
    Area *areaFromConfig(const QString &f_file, const QString &f_section) const;
    // The files the areas have their settings in.
    QStringList configFiles() const;
    QStringList floorNames() const;

    // The floor-wide music catalog every jukebox layers its customs on.
    // The timer that everybody on the server sees.
    Countdown &timer() { return m_timer; }
    const Countdown &timer() const { return m_timer; }

    Floor &defaultFloor() { return m_default_floor; }
    const Floor &defaultFloor() const { return m_default_floor; }

    // --- Building and config ---

    // Assembles floors and areas from the areas config; f_rules_path is the
    // raw areas.json the rule declarations load from.
    void buildFromConfig(const QString &f_rules_path);

    // Puts the rules from this file in place of those that came from a file
    // before.
    void applyConfigRules(const QString &f_path);
    // Gives their function to rules that had to wait for a plugin.
    void connectRules();

    // --- Rules ---

    // The rules that count for this: first those of the area, then those of its
    // floor that the area has none of the same name for.
    QVector<AreaRule> rulesFor(const Area &f_area, const ActionInfo &f_info) const;

    // --- Saving ---

    // Saving only replaces what the server manages. Grants and everything
    // else somebody wrote into the files moves along with its area or floor.
    std::optional<QString> save(const QString &f_path);
    std::optional<QString> saveFloor(int f_floor_id, const QString &f_path);

    // --- Reshaping. The returned mapping is old area id -> new id, -1 for
    // --- removed; the server moves its clients with it.

    int createArea(const QString &f_name, int f_floor_id);
    int createFloor(const QString &f_name);
    bool renameArea(int f_area_id, const QString &f_name);
    bool renameFloor(int f_floor_id, const QString &f_name);
    std::optional<QString> removeArea(int f_area_id, QVector<int> &f_mapping);
    std::optional<QString> removeFloor(int f_floor_id, QVector<int> &f_mapping);

    // Loads a floor file: a same-named floor is replaced in place, an
    // unknown one becomes a new floor.
    std::optional<QString> loadFloorFile(const QString &f_name, const QString &f_path,
                                         int &f_floor_id, QVector<int> &f_mapping);

    // Tears every floor and area down and rebuilds from config. The caller
    // re-places its clients afterwards.
    void rebuild(const QString &f_rules_path);

  Q_SIGNALS:
    // The rules of areas and floors were read from a file.
    void rulesRead();

    // A new area exists; the server wires its jukebox packets and the
    // area-update broadcaster here.
    void areaBuilt(akashi::Area *f_area);

    // Fires before an area is deleted so nothing keeps a pointer to it.
    void areaAboutToBeRemoved(akashi::Area *f_area);

  private:
    Area *buildArea(int f_area_id, const QString &f_name, int f_floor_id,
                    QSettings *f_settings = nullptr, const QString &f_settings_group = {});
    void applyDefaultFloorRules(Floor &f_floor);
    // Adds rules and gives them their functions.
    void attach(QVector<AreaRule> f_new, QVector<AreaRule> &f_rules) const;

    // Deletes the given areas and renumbers the survivors; returns the
    // old-to-new id mapping.
    QVector<int> compactAreas(QVector<int> f_removed_ids);

    RuleRegistry *m_rules;
    QSettings *m_areas_ini;

    QVector<Area *> m_areas;
    QStringList m_area_names;
    QVector<Floor> m_floors;
    Floor m_default_floor;
    Countdown m_timer;
};

} // namespace akashi
