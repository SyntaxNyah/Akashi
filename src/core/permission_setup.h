#pragma once

#include "akashi_core_export.h"

#include <QSet>
#include <QString>
#include <QStringList>

namespace akashi {

class AclRolesHandler;
class ConfigStore;
struct Grant;
class PermissionRegistry;
struct PermissionQuery;
class World;

// Fills the permission registry: the permissions of the server itself, the
// roles from permissions.json and the grants from areas.json.
class PermissionSetup
{
  public:
    PermissionSetup(PermissionRegistry &f_permissions, AclRolesHandler &f_roles, World &f_world, const ConfigStore &f_config);

    void registerCorePermissions();

    // Reads everything again. Needed after every change to the files, and when
    // a plugin brought permissions that the files may name.
    void reload();
    // Puts the grants from areas.json in place of those that came from there
    // before. Needed whenever areas got other IDs.
    void applyConfigGrants();

    // "Courtroom" for a grant that holds there, and nothing for one that holds
    // everywhere.
    QString placeName(const Grant &f_grant) const;
    // Every role, group and grant in a fixed order, for --check-config.
    AKASHI_CORE_EXPORT void print() const;

  private:
    // What everybody may do: the "everyone" part of permissions.json, or the
    // usual list without one.
    void applyBaseline();
    // A role with a permission that does not exist gives nothing at all until
    // the file is corrected, and the log says so.
    void dropUnknownRoles();
    void readCmPowers();

    QStringList rolesWorn(const PermissionQuery &f_query) const;
    bool roleHolds(const QString &f_role_id, const QString &f_permission) const;
    bool offersLockPassage(const PermissionQuery &f_query) const;

    PermissionRegistry &m_permissions;
    AclRolesHandler &m_roles;
    World &m_world;
    const ConfigStore &m_config;
    // What the owners of an area may do in it.
    QSet<QString> m_cm_powers;
};

} // namespace akashi
