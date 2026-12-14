#include "core/area_rules.h"

#include "core/client_identity.h"
#include "core/client_person.h"
#include "world/area.h"
#include "world/floor.h"
#include "world/rule_registry.h"
#include "world/world.h"

namespace akashi {

AreaRules::AreaRules(const World &f_world, RuleRegistry &f_rules, ServiceRegistry *f_services) :
    m_world(f_world),
    m_rules(f_rules),
    m_services(f_services)
{}

// Values of the event itself win, like the character that an IC message names.
static void addPlayer(RuleContext &f_context, const ClientIdentity &f_identity, const QVariantMap &f_values)
{
    f_context.client_session_id = f_identity.person().sessionId();
    f_context.client_identity_id = f_identity.id();
    f_context.payload = {{QStringLiteral("client_session_id"), f_context.client_session_id},
                         {QStringLiteral("client_identity_id"), f_context.client_identity_id},
                         {QStringLiteral("char_name"), f_identity.character()},
                         {QStringLiteral("ooc_name"), f_identity.oocName()}};
    f_context.payload.insert(f_values);
}

Refusal AreaRules::check(const ClientIdentity &f_identity, const QString &f_event, const QVariantMap &f_values) const
{
    const Area *l_area = f_identity.area();
    if (!l_area) {
        return std::nullopt;
    }
    RuleContext l_context = context(*l_area);
    addPlayer(l_context, f_identity, f_values);
    return check(*l_area, f_event, l_context);
}

void AreaRules::tell(const ClientIdentity &f_identity, const QString &f_event, const QVariantMap &f_values) const
{
    if (const Area *l_area = f_identity.area()) {
        RuleContext l_context = context(*l_area);
        addPlayer(l_context, f_identity, f_values);
        tell(*l_area, f_event, l_context);
    }
}

RuleContext AreaRules::context(const Area &f_area) const
{
    RuleContext l_context;
    l_context.area_id = f_area.id();
    l_context.floor_id = f_area.floorId();
    l_context.services = m_services;
    return l_context;
}

Refusal AreaRules::check(const Area &f_area, const QString &f_event, const RuleContext &f_context) const
{
    const Floor *l_floor = m_world.floorById(f_area.floorId());
    const RuleVerdict l_verdict = RuleRegistry::checkBefore(f_event, f_context, f_area.beforeRules(), l_floor ? l_floor->before_rules : QVector<BeforeRuleEntry>());
    return l_verdict.allowed ? std::nullopt : Refusal(l_verdict.reason);
}

QVariantMap AreaRules::change(const Area &f_area, const QString &f_event, const RuleContext &f_context) const
{
    const Floor *l_floor = m_world.floorById(f_area.floorId());
    return RuleRegistry::runTransforms(f_event, f_context, f_area.transformRules(), l_floor ? l_floor->transform_rules : QVector<TransformRuleEntry>());
}

void AreaRules::tell(const Area &f_area, const QString &f_event, const RuleContext &f_context) const
{
    const Floor *l_floor = m_world.floorById(f_area.floorId());
    RuleRegistry::runAfter(f_event, f_context, f_area.afterRules(), l_floor ? l_floor->after_rules : QVector<AfterRuleEntry>());
    m_rules.notifyObservers(f_event, f_context);
}

} // namespace akashi
