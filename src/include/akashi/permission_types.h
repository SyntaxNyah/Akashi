#pragma once

#include <QSet>
#include <QString>

#include <functional>

namespace akashi {

struct PermissionInfo
{
    QString id;
    QString display_name;
    QString description;
    QString category;
    // Restricted acts never ride an everyone-shaped offer, whatever the
    // scope. Checked at every door a grant can come through, so a plugin
    // may mark its own act a role grant too.
    bool restricted = false;
};

struct PermissionQuery
{
    QString permission;
    int client_identity_id = -1; // the identity that asks, which can own an area
    int area_id = -1;
    int floor_id = -1; // the floor the area sits on, for floor-scope offers
    bool is_authenticated = false;
    QString auth_type;
    QString acl_role_id;
    QString ipid;            // the person key for person-audience grants
    bool is_joined = false;  // everyone-audience covers joined sessions only
    QSet<QString> sanctions; // the actor's active sanctions, for the mask stage
};

// A live fact the world knows and a grant cannot express: the area's
// lock, a plugin's own condition. A source agrees or it does not - it
// never names a permission, so it cannot answer a question it was not
// asked. Sources only ever add; there is no deny form.
using GrantSource = std::function<bool(const PermissionQuery &)>;

} // namespace akashi
