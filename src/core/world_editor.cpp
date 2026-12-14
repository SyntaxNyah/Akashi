#include "core/world_editor.h"

#include "core/area_rules.h"
#include "core/arup_broadcaster.h"
#include "core/broadcaster.h"
#include "core/character_list.h"
#include "core/client_identity.h"
#include "core/client_person.h"
#include "core/permission_registry.h"
#include "core/permission_setup.h"
#include "core/player_directory.h"
#include "protocol/ao2/chat.h"
#include "settings/config_store.h"
#include "shared/files.h"
#include "world/area.h"
#include "world/config_loading.h"
#include "world/floor.h"
#include "world/world.h"

#include <QFileInfo>

#include <algorithm>

namespace akashi {

WorldEditor::WorldEditor(World &f_world, const PlayerDirectory &f_players, const CharacterList &f_characters, const Broadcaster &f_broadcaster,
                         const AreaRules &f_rules, ArupBroadcaster &f_area_updates, ConfigStore &f_config, PermissionRegistry &f_permissions, PermissionSetup &f_permission_setup) :
    m_world(f_world),
    m_players(f_players),
    m_characters(f_characters),
    m_broadcaster(f_broadcaster),
    m_rules(f_rules),
    m_area_updates(f_area_updates),
    m_config(f_config),
    m_permissions(f_permissions),
    m_permission_setup(f_permission_setup)
{}

int WorldEditor::createArea(const QString &f_name, int f_floor_id)
{
    const int l_area_id = m_world.createArea(f_name, f_floor_id);
    if (l_area_id >= 0) {
        updateFloor(f_floor_id);
    }
    return l_area_id;
}

int WorldEditor::createFloor(const QString &f_name) { return m_world.createFloor(f_name); }

bool WorldEditor::renameArea(int f_area_id, const QString &f_name)
{
    if (!m_world.renameArea(f_area_id, f_name)) {
        return false;
    }
    updateFloor(m_world.floorIdForArea(f_area_id));
    return true;
}

bool WorldEditor::renameFloor(int f_floor_id, const QString &f_name)
{
    if (!m_world.renameFloor(f_floor_id, f_name)) {
        return false;
    }
    updateFloor(f_floor_id);
    return true;
}

std::optional<QString> WorldEditor::removeArea(int f_area_id)
{
    const int l_floor_id = m_world.floorIdForArea(f_area_id);
    QVector<int> l_new_ids;
    if (auto l_error = m_world.removeArea(f_area_id, l_new_ids)) {
        return l_error;
    }
    renumberAreas(l_new_ids);
    updateFloor(l_floor_id);
    return std::nullopt;
}

std::optional<QString> WorldEditor::removeFloor(int f_floor_id)
{
    QVector<int> l_new_ids;
    if (auto l_error = m_world.removeFloor(f_floor_id, l_new_ids)) {
        return l_error;
    }
    m_area_updates.removeFloor(f_floor_id);
    renumberAreas(l_new_ids);
    QVector<int> l_new_floor_ids;
    for (int l_old = 0; l_old <= m_world.floorCount(); ++l_old) {
        l_new_floor_ids.append(l_old == f_floor_id ? -1 : l_old - (l_old > f_floor_id ? 1 : 0));
    }
    m_permissions.renumberPlaces(GrantScope::Floor, l_new_floor_ids);
    for (int i = 0; i < m_world.floorCount(); ++i) {
        updateFloor(i);
    }
    return std::nullopt;
}

std::optional<QString> WorldEditor::save() const { return m_world.save(areasFile()); }

std::optional<QString> WorldEditor::reload()
{
    // Looked at before anything is taken down.
    m_config.reload();
    if (config::areaSections(*m_config.settings(QStringLiteral("areas"))).isEmpty()) {
        return QStringLiteral("areas.json defines no areas; the world stays as it is.");
    }
    const QVector<Place> l_places = places([](const ClientIdentity &) { return true; });
    const QList<ClientIdentity *> l_identities = m_players.identities();
    for (ClientIdentity *l_identity : l_identities) {
        if (!l_identity->person().isJoined()) {
            l_identity->setAreaId(0);
        }
    }

    m_area_updates.clear();
    m_world.rebuild(areasFile());
    // The numbers mean other places now.
    m_permission_setup.applyConfigGrants();

    for (const Place &l_place : l_places) {
        putInto(*l_place.identity, std::max<int>(m_world.areaNames().indexOf(l_place.area_name), 0));
    }
    const QVector<Area *> l_areas = m_world.areas();
    for (const Area *l_area : l_areas) {
        m_broadcaster.takenCharacters(*l_area);
    }
    return std::nullopt;
}

std::optional<QString> WorldEditor::saveFloor(int f_floor_id) const
{
    const Floor *l_floor = m_world.floorById(f_floor_id);
    if (!l_floor) {
        return QStringLiteral("There is no floor with that ID.");
    }
    const auto l_file_name = sanitizedFileName(QString(l_floor->name).replace(' ', '_'));
    if (!l_file_name) {
        return QStringLiteral("The floor's name does not work as a file name.");
    }
    return m_world.saveFloor(f_floor_id, QFileInfo(m_config.filePath("floors/" + *l_file_name + ".json")).absoluteFilePath());
}

std::optional<QString> WorldEditor::loadFloor(const QString &f_name)
{
    const auto l_file_name = sanitizedFileName(QString(f_name).replace(' ', '_'));
    if (!l_file_name) {
        return QStringLiteral("That does not look like a floor name.");
    }
    const QString l_path = QFileInfo(m_config.filePath("floors/" + *l_file_name + ".json")).absoluteFilePath();
    if (!QFileInfo::exists(l_path)) {
        return QStringLiteral("There is no saved floor named ") + f_name + QStringLiteral(".");
    }

    QVector<Place> l_places;
    if (const Floor *l_existing = m_world.floorByName(f_name)) {
        l_places = places([this, l_id = l_existing->id](const ClientIdentity &f_identity) { return m_world.floorIdForArea(f_identity.areaId()) == l_id; });
    }
    int l_floor_id = -1;
    QVector<int> l_new_ids;
    if (auto l_error = m_world.loadFloorFile(f_name, l_path, l_floor_id, l_new_ids)) {
        return l_error;
    }
    renumberAreas(l_new_ids);
    m_permission_setup.applyConfigGrants();

    const Floor *l_floor = m_world.floorById(l_floor_id);
    for (const Place &l_place : std::as_const(l_places)) {
        int l_area_id = l_floor->area_ids.first();
        for (const int l_candidate : l_floor->area_ids) {
            if (m_world.areaName(l_candidate) == l_place.area_name) {
                l_area_id = l_candidate;
            }
        }
        putInto(*l_place.identity, l_area_id);
    }
    for (const int l_area_id : l_floor->area_ids) {
        m_broadcaster.takenCharacters(*m_world.areaById(l_area_id));
    }
    return std::nullopt;
}

void WorldEditor::reloadRules() { m_world.applyConfigRules(areasFile()); }

QString WorldEditor::areasFile() const { return QFileInfo(m_config.filePath(QStringLiteral("areas.json"))).absoluteFilePath(); }

void WorldEditor::updateFloor(int f_floor_id) const
{
    const QList<ClientIdentity *> l_identities = m_players.identities();
    for (ClientIdentity *l_identity : l_identities) {
        if (l_identity->person().isJoined() && m_world.floorIdForArea(l_identity->areaId()) == f_floor_id) {
            l_identity->sendPacket(ao2::AreaListToClient{.names = m_world.areaNamesAround(l_identity->areaId())}.write());
            m_area_updates.sendFullArup(l_identity->id(), f_floor_id);
        }
    }
}

void WorldEditor::renumberAreas(const QVector<int> &f_new_ids)
{
    m_permissions.renumberPlaces(GrantScope::Area, f_new_ids);
    const QList<ClientIdentity *> l_identities = m_players.identities();
    for (ClientIdentity *l_identity : l_identities) {
        const int l_old = l_identity->areaId();
        if (l_old >= 0 && l_old < f_new_ids.size() && f_new_ids[l_old] != l_old) {
            // Only somebody who is still joining can be bound for an area that
            // was removed.
            l_identity->setAreaId(std::max(f_new_ids[l_old], 0));
        }
    }
}

QVector<WorldEditor::Place> WorldEditor::places(const std::function<bool(const ClientIdentity &)> &f_counts) const
{
    QVector<Place> l_places;
    const QList<ClientIdentity *> l_identities = m_players.identities();
    for (ClientIdentity *l_identity : l_identities) {
        if (l_identity->person().isJoined() && f_counts(*l_identity)) {
            l_places.append({l_identity, m_world.areaName(l_identity->areaId())});
        }
    }
    return l_places;
}

void WorldEditor::putInto(ClientIdentity &f_identity, int f_area_id) const
{
    f_identity.setAreaId(f_area_id);
    m_world.areaById(f_area_id)->enter(m_characters.idOf(f_identity.character()), f_identity.id());
    // The rules for somebody who enters also send what the new area looks like.
    m_rules.tell(f_identity, AreaEvents::PlayerJoined, {{QStringLiteral("from_area"), -1}, {QStringLiteral("from_floor"), -1}});
}

} // namespace akashi
