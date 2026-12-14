#include "core/permission_setup.h"

#include "akashi/logging_categories.h"
#include "core/permission_registry.h"
#include "settings/config_store.h"
#include "world/area.h"
#include "world/config_loading.h"
#include "world/floor.h"
#include "world/world.h"

#include <QTextStream>

#include <algorithm>
#include <functional>

namespace akashi {

// What the owners of an area are: a group in the roles file, worn like a role.
static const QString CM_ROLE = QStringLiteral("@cm");

PermissionSetup::PermissionSetup(PermissionRegistry &f_permissions, AclRolesHandler &f_roles, World &f_world, const ConfigStore &f_config) :
    m_permissions(f_permissions),
    m_roles(f_roles),
    m_world(f_world),
    m_config(f_config)
{
    m_roles.loadFile(m_config.filePath(QStringLiteral("permissions.json")));
    readCmPowers();
}

void PermissionSetup::registerCorePermissions()
{
    // Register the built-in permissions from the one catalog: the id,
    // the words the operator sees, and the two policy columns.
    for (const permission::CatalogEntry &l_entry : permission::catalog()) {
        m_permissions.registerPermission(
            {l_entry.id, l_entry.display_name, {}, l_entry.category, l_entry.restricted},
            QStringLiteral("core"));
    }

    // The user baseline: finishing the join handshake is the grant, a
    // declared server-scope everyone-offer instead of a resolver rule.
    // The one core-owned everyone-grant left - it covers only the
    // login-and-account door and packet dispatch, so authenticating
    // always works. Everything else, the speech-and-play baseline
    // included, comes from the everyone section (or the stock default)
    // through applyBaseline, and a whitelist server may close
    // all of it.
    m_permissions.addGrant({permission::user, Audience::everyone(), GrantScope::Server, -1, QStringLiteral("core")});

    // The block sanctions stay masks - the model's one subtraction takes
    // exactly one act away, whatever grants it, staff grants included.
    m_permissions.registerSanctionMask(sanction::muted, permission::ic_chat, QStringLiteral("core"));
    m_permissions.registerSanctionMask(sanction::ooc_muted, permission::ooc_chat, QStringLiteral("core"));
    m_permissions.registerSanctionMask(sanction::dj_blocked, permission::change_music, QStringLiteral("core"));
    m_permissions.registerSanctionMask(sanction::wtce_blocked, permission::use_wtce, QStringLiteral("core"));

    // Which roles an actor wears here, and what a worn role holds. These
    // two answer for authentication, the simple-auth blanket and area
    // ownership together - three of the old grant sources.
    m_permissions.setRoleProvider(std::bind_front(&PermissionSetup::rolesWorn, this));
    m_permissions.setRoleHolds(std::bind_front(&PermissionSetup::roleHolds, this));

    // The one live fact left as a predicate. It answers about entering
    // and nothing else, so no other query pays for asking it.
    m_permissions.registerGrantSource(
        QStringLiteral("lock_state"), QStringLiteral("the area's lock"),
        std::bind_front(&PermissionSetup::offersLockPassage, this), QStringLiteral("core"),
        {permission::area_enter});
}

void PermissionSetup::reload()
{
    // Everything that can change what the permission system knows runs
    // exactly this, in this order: the file first, then the keyring it
    // defines, then the offers compiled against the catalog, then the
    // quarantine over whatever is left.
    m_roles.loadFile(m_config.filePath("permissions.json"));
    readCmPowers();
    applyConfigGrants();
    applyBaseline();
    dropUnknownRoles();
}

// Turns one declaration into grant entries: the @group reference or
// single permission expanded, the audience parsed, every name checked
// against the catalog - unknowns warn loudly and are skipped, so a typo
// never loads as policy.
static QVector<Grant> compileGrantDeclaration(const config::GrantDeclaration &f_declaration,
                                              GrantScope f_scope, int f_place_id, const QString &f_where,
                                              const AclRolesHandler &f_roles,
                                              const PermissionRegistry &f_registry)
{
    Audience l_audience;
    if (f_declaration.audience.compare(QStringLiteral("everyone"), Qt::CaseInsensitive) == 0) {
        l_audience = Audience::everyone();
    }
    else if (f_declaration.audience.compare(QStringLiteral("participants"), Qt::CaseInsensitive) == 0) {
        l_audience = Audience::participants();
    }
    else if (f_declaration.audience.startsWith(QStringLiteral("role:"), Qt::CaseInsensitive)) {
        l_audience = Audience::role(f_declaration.audience.mid(5));
    }
    else {
        qCWarning(akashiConfig) << f_where << "grants" << f_declaration.permission << "to unknown audience" << f_declaration.audience << R"(- use "everyone", "participants" or "role:<id>". The grant was skipped.)";
        return {};
    }

    QStringList l_permissions;
    if (f_declaration.permission.startsWith(QLatin1Char('@'))) {
        if (!f_roles.groupExists(f_declaration.permission)) {
            qCWarning(akashiConfig) << f_where << "grants unknown group" << f_declaration.permission << "- the grant was skipped.";
            return {};
        }
        l_permissions = f_roles.groupMembers(f_declaration.permission);
    }
    else if (const auto l_alias = permission::legacyAliases().constFind(f_declaration.permission.toLower());
             l_alias != permission::legacyAliases().constEnd()) {
        qCWarning(akashiConfig) << f_where << "grants" << f_declaration.permission << "by its legacy name - now" << l_alias->join(QStringLiteral(", ")) << "- update the file.";
        l_permissions = *l_alias;
    }
    else {
        l_permissions.append(f_declaration.permission.toLower());
    }

    // Parsing ends here; whether an offer may stand is the registry's
    // question, asked the same way at every door a grant comes through.
    QVector<Grant> l_grants;
    for (const QString &l_permission : std::as_const(l_permissions)) {
        const std::optional<Grant> l_admitted = f_registry.admit(
            {l_permission, l_audience, f_scope, f_place_id, QStringLiteral("config")}, f_where);
        if (l_admitted) {
            l_grants.append(*l_admitted);
        }
    }
    return l_grants;
}

void PermissionSetup::applyConfigGrants()
{
    // Config grants are replaced wholesale, like config rules: core and
    // runtime entries stay untouched. Every scope lives in the registry
    // now, so clearing them is one call instead of a walk over the world.
    m_permissions.removeGrantsByOwner(QStringLiteral("config"));

    const auto l_add = [this](const QVector<config::GrantDeclaration> &f_declarations, GrantScope f_scope, int f_place_id, const QString &f_where) {
        for (const config::GrantDeclaration &l_declaration : f_declarations) {
            const QVector<Grant> l_grants = compileGrantDeclaration(l_declaration, f_scope, f_place_id, f_where, m_roles, m_permissions);
            for (const Grant &l_grant : l_grants) {
                m_permissions.addGrant(l_grant);
            }
        }
    };
    // Areas of a floor that came from its own file have their grants there.
    const QStringList l_files = m_world.configFiles();
    for (const QString &l_file : l_files) {
        const config::AreaGrantsConfig l_config = config::loadAreaGrants(l_file);
        for (auto it = l_config.floor_grants.constBegin(); it != l_config.floor_grants.constEnd(); ++it) {
            const QVector<Floor> &l_floors = m_world.floors();
            const auto l_floor = std::find_if(l_floors.cbegin(), l_floors.cend(), [&](const Floor &f_floor) {
                return f_floor.config_name == it.key() && !f_floor.area_ids.isEmpty() && m_world.areaById(f_floor.area_ids.first())->configPlace().file == l_file;
            });
            if (l_floor == l_floors.cend()) {
                qCWarning(akashiConfig) << l_file << "declares grants for unknown floor" << it.key();
                continue;
            }
            l_add(it.value(), GrantScope::Floor, l_floor->id, QStringLiteral("floor ") + l_floor->name);
        }
        for (auto it = l_config.area_grants.constBegin(); it != l_config.area_grants.constEnd(); ++it) {
            const Area *l_area = m_world.areaFromConfig(l_file, it.key());
            if (!l_area) {
                qCWarning(akashiConfig) << l_file << "declares grants for unknown area" << it.key();
                continue;
            }
            l_add(it.value(), GrantScope::Area, l_area->id(), QStringLiteral("area ") + l_area->name());
        }
    }
}

void PermissionSetup::applyBaseline()
{
    // The ordinary-operation baseline: the everyone section decides what a
    // joined person may do, or the stock default applies when no section
    // exists (a converted 1.9 file keeps stock behavior). Replaced
    // wholesale like config grants; the lifecycle floor stays core-owned
    // and untouchable from here. addGrant refuses the restricted acts and
    // the unknown names on the way in.
    m_permissions.removeGrantsByOwner(QStringLiteral("baseline"));
    const QStringList l_names = m_roles.everyoneBaseline().value_or(permission::defaultBaseline());
    for (const QString &l_name : l_names) {
        const std::optional<Grant> l_admitted = m_permissions.admit(
            {l_name, Audience::everyone(), GrantScope::Server, -1, QStringLiteral("baseline")},
            QStringLiteral("the everyone section"));
        if (l_admitted) {
            m_permissions.addGrant(*l_admitted);
        }
    }
}

void PermissionSetup::dropUnknownRoles()
{
    const QStringList l_role_ids = m_roles.roleIds();
    for (const QString &l_role_id : l_role_ids) {
        const QSet<QString> l_permissions = m_roles.roleById(l_role_id).permissions();
        QStringList l_unknown;
        for (const QString &l_permission : l_permissions) {
            if (!m_permissions.isRegistered(l_permission)) {
                l_unknown << l_permission;
            }
        }
        if (!l_unknown.isEmpty()) {
            l_unknown.sort();
            qCCritical(akashiConfig) << "permissions: role" << l_role_id << "grants unknown permission(s)" << l_unknown.join(QStringLiteral(", ")) << "- the role is quarantined and grants nothing until the file is fixed.";
            m_roles.removeRole(l_role_id);
        }
    }
}

void PermissionSetup::readCmPowers()
{
    // The keyring an area's owners wear: the @cm group if the roles file
    // declares one, otherwise the stock bundle. The area.cm status rides
    // along, so being CM and being able to act as one arrive together.
    QStringList l_powers = m_roles.groupExists(CM_ROLE)
                               ? m_roles.groupMembers(CM_ROLE)
                               : permission::defaultCmPowers();
    l_powers << permission::area_cm;
    m_cm_powers = QSet<QString>(l_powers.begin(), l_powers.end());
}

// The roles an actor wears where they are standing. Authentication puts
// one on; owning the area puts the case-manager keyring on beside it, so
// a CM's powers arrive and leave with the owner list rather than through
// a bundle of synthesized grants.
QStringList PermissionSetup::rolesWorn(const PermissionQuery &f_query) const
{
    QStringList l_worn;
    if (f_query.is_authenticated) {
        // The simple-auth blanket is wearing SUPER - the hatch said out
        // loud, so /why names a role instead of a special case.
        l_worn << (f_query.auth_type == QStringLiteral("simple")
                       ? AclRolesHandler::SUPER_ID
                       : f_query.acl_role_id);
    }
    const Area *l_area = m_world.areaById(f_query.area_id);
    if (l_area && l_area->owners().contains(f_query.client_identity_id)) {
        l_worn << CM_ROLE;
    }
    l_worn.removeAll(QString());
    return l_worn;
}

// What a worn role holds. Ordinary roles answer from the roles file,
// super included - that wildcard has exactly one implementation, in
// AclRole::canPerform. The case-manager keyring is a group rather than a
// role anyone logs into, so it answers from the compiled bundle.
bool PermissionSetup::roleHolds(const QString &f_role_id, const QString &f_permission) const
{
    if (f_role_id == CM_ROLE) {
        return m_cm_powers.contains(f_permission);
    }
    return m_roles.roleById(f_role_id).canPerform(f_permission);
}

// The lock's live answer: a free or spectatable area lets anyone in, a
// locked one lets in the people its invite list names. Staff pass
// through their role instead.
bool PermissionSetup::offersLockPassage(const PermissionQuery &f_query) const
{
    const Area *l_area = m_world.areaById(f_query.area_id);
    if (!l_area) {
        return false;
    }
    return l_area->lockState() != Area::LockState::Locked || l_area->invited().contains(f_query.client_identity_id);
}

QString PermissionSetup::placeName(const Grant &f_grant) const
{
    switch (f_grant.scope) {
    case GrantScope::Server:
        return {};
    case GrantScope::Floor:
        if (const Floor *l_floor = m_world.floorById(f_grant.place_id)) {
            return l_floor->name;
        }
        return {};
    case GrantScope::Area:
        if (const Area *l_area = m_world.areaById(f_grant.place_id)) {
            return l_area->name();
        }
        return {};
    }
    return {};
}

void PermissionSetup::print() const
{
    QTextStream l_out(stdout);
    const auto l_sorted_rows = [this](const auto &f_grants) {
        QStringList l_rows;
        for (const Grant &l_grant : f_grants)
            l_rows << "  " + describeGrant(l_grant, placeName(l_grant));
        l_rows.sort();
        return l_rows;
    };

    l_out << "== Compiled offers ==\n";
    l_out << "Roles:\n";
    const QStringList l_role_ids = m_roles.roleIds();
    for (const QString &l_role_id : l_role_ids) {
        QStringList l_permissions(m_roles.roleById(l_role_id).permissions().begin(),
                                  m_roles.roleById(l_role_id).permissions().end());
        l_permissions.sort();
        l_out << "  " << l_role_id << ": " << (l_permissions.isEmpty() ? QStringLiteral("(nothing)") : l_permissions.join(QStringLiteral(", "))) << "\n";
    }
    l_out << "Groups:\n";
    const QStringList l_group_names = m_roles.groupNames();
    for (const QString &l_group : l_group_names) {
        QStringList l_members = m_roles.groupMembers(l_group);
        l_members.sort();
        l_out << "  @" << l_group << ": " << l_members.join(QStringLiteral(", ")) << "\n";
    }
    // One store, so the dump groups by what each offer says about itself
    // rather than by the container it was filed in.
    l_out << "Grants:\n";
    const QStringList l_rows = l_sorted_rows(m_permissions.grants());
    for (const QString &l_row : l_rows)
        l_out << l_row << "\n";
    l_out.flush();
}

} // namespace akashi
