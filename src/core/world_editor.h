#pragma once

#include <QString>
#include <QVector>

#include <functional>
#include <optional>

namespace akashi {

class AreaRules;
class ArupBroadcaster;
class Broadcaster;
class CharacterList;
class ClientIdentity;
class ConfigStore;
class PermissionRegistry;
class PermissionSetup;
class PlayerDirectory;
class World;

// Changes which floors and areas there are while people play, and reads and
// writes them. Everybody keeps a place, and their list of areas stays right.
//
// What returns a text was refused, and the text says why.
class WorldEditor
{
  public:
    WorldEditor(World &f_world, const PlayerDirectory &f_players, const CharacterList &f_characters, const Broadcaster &f_broadcaster,
                const AreaRules &f_rules, ArupBroadcaster &f_area_updates, ConfigStore &f_config, PermissionRegistry &f_permissions, PermissionSetup &f_permission_setup);

    // The ID of the new one, or -1 when the name or the floor is no good.
    int createArea(const QString &f_name, int f_floor_id);
    // The new floor has one area and the usual rules.
    int createFloor(const QString &f_name);
    bool renameArea(int f_area_id, const QString &f_name);
    bool renameFloor(int f_floor_id, const QString &f_name);
    // Only when nobody is there. Every area after it gets another ID.
    std::optional<QString> removeArea(int f_area_id);
    std::optional<QString> removeFloor(int f_floor_id);

    // Writes areas.json, without the rules of the server itself and of plugins.
    std::optional<QString> save() const;
    // Builds everything again from areas.json. People stay in the area with the
    // same name if there is one.
    std::optional<QString> reload();
    // The same for one floor, in config/floors. Loading replaces the floor with
    // that name, or adds it.
    std::optional<QString> saveFloor(int f_floor_id) const;
    std::optional<QString> loadFloor(const QString &f_name);

    // Puts the rules from areas.json in place of those that came from there
    // before. Reloading the settings leaves rules alone, so that what somebody
    // changed with a command stays.
    void reloadRules();

  private:
    struct Place
    {
        ClientIdentity *identity;
        QString area_name;
    };

    QString areasFile() const;
    // Sends the list of areas and how they are doing to everybody on the floor.
    void updateFloor(int f_floor_id) const;
    // Areas got other IDs: the old one is the position, -1 is a removed one.
    void renumberAreas(const QVector<int> &f_new_ids);
    // Where everybody is who joined, if f_counts says that it matters.
    QVector<Place> places(const std::function<bool(const ClientIdentity &f_identity)> &f_counts) const;
    void putInto(ClientIdentity &f_identity, int f_area_id) const;

    World &m_world;
    const PlayerDirectory &m_players;
    const CharacterList &m_characters;
    const Broadcaster &m_broadcaster;
    const AreaRules &m_rules;
    ArupBroadcaster &m_area_updates;
    ConfigStore &m_config;
    PermissionRegistry &m_permissions;
    PermissionSetup &m_permission_setup;
};

} // namespace akashi
