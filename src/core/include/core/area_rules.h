#pragma once

// Server internals: this can change with any server build. A plugin that
// includes it lists "internals" in its plugin.json and is rebuilt with every
// server.

#include "akashi/action.h"
#include "akashi/area_rule.h"
#include "akashi_core_export.h"

#include <QString>
#include <QVariantMap>

namespace akashi {

class Area;
class ClientIdentity;
class RuleRegistry;
class ServiceRegistry;
class World;

// Asks the rules of an area and its floor, and tells them what happened.
class AKASHI_CORE_EXPORT AreaRules
{
  public:
    AreaRules(const World &f_world, RuleRegistry &f_rules, ServiceRegistry *f_services);

    // For something that a player does where they are. Why the rules are
    // against it, if they are.
    Refusal check(const ClientIdentity &f_identity, const QString &f_event, const QVariantMap &f_values = {}) const;
    // It has happened. The observers are told too.
    void tell(const ClientIdentity &f_identity, const QString &f_event, const QVariantMap &f_values = {}) const;

    // The same for those who say themselves what the rules get to see. They
    // start with what context() gives them.
    RuleContext context(const Area &f_area) const;
    Refusal check(const Area &f_area, const QString &f_event, const RuleContext &f_context) const;
    // The values as the rules want them.
    QVariantMap change(const Area &f_area, const QString &f_event, const RuleContext &f_context) const;
    void tell(const Area &f_area, const QString &f_event, const RuleContext &f_context) const;

  private:
    const World &m_world;
    RuleRegistry &m_rules;
    ServiceRegistry *m_services;
};

} // namespace akashi
