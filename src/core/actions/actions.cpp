#include "core/actions.h"

#include "akashi/area_rule.h"
#include "akashi/log_event.h"
#include "akashi/logging_categories.h"
#include "core/client_identity.h"
#include "core/player_directory.h"
#include "log/log.h"
#include "world/area.h"
#include "world/floor.h"
#include "world/rule_registry.h"
#include "world/world.h"

#include <QSet>

namespace akashi {

// More actions in a row than this means that plugins keep setting each other
// off.
static const int MAX_DEPTH = 8;

static bool isEnum(const QMetaProperty &f_property)
{
    return f_property.metaType().flags().testFlag(QMetaType::IsEnumeration);
}

// Plugins see the enum value Play as "play".
static QString withFirstLetter(QString f_text, QChar (QChar::*f_change)() const)
{
    if (!f_text.isEmpty()) {
        f_text[0] = (f_text.at(0).*f_change)();
    }
    return f_text;
}

QVariantMap ActionValues::read() const
{
    QVariantMap l_values;
    for (int i = 0; i < meta->propertyCount(); ++i) {
        const QMetaProperty l_property = meta->property(i);
        const QVariant l_value = l_property.readOnGadget(values);
        l_values.insert(QString::fromLatin1(l_property.name()),
                        isEnum(l_property) ? withFirstLetter(l_value.toString(), &QChar::toLower) : l_value);
    }
    return l_values;
}

std::optional<QList<std::pair<QMetaProperty, QVariant>>> ActionValues::convert(const QVariantMap &f_values) const
{
    QList<std::pair<QMetaProperty, QVariant>> l_new;
    for (auto it = f_values.constBegin(); it != f_values.constEnd(); ++it) {
        const QMetaProperty l_property = meta->property(meta->indexOfProperty(it.key().toLatin1().constData()));
        if (!l_property.isValid()) {
            return std::nullopt;
        }
        // Qt would also take a number for an enum, even one it does not have.
        const QVariant l_given = isEnum(l_property) ? withFirstLetter(it.value().toString(), &QChar::toUpper) : it.value();
        QVariant l_value = l_given;
        if (!l_value.convert(l_property.metaType()) || (isEnum(l_property) && l_value.toString() != l_given.toString())) {
            return std::nullopt;
        }
        l_new.append({l_property, l_value});
    }
    return l_new;
}

bool ActionValues::write(const QVariantMap &f_values) const
{
    const auto l_new = convert(f_values);
    if (!l_new) {
        return false;
    }
    for (const auto &[l_property, l_value] : *l_new) {
        l_property.writeOnGadget(values, l_value);
    }
    return true;
}

Refusal noPermissionNeeded(const ClientIdentity &) { return std::nullopt; }

Actions::Actions(World &f_world, const PlayerDirectory &f_players, RuleRegistry &f_rules, Log &f_log, ServiceRegistry *f_services) :
    m_world(f_world),
    m_players(f_players),
    m_rules(f_rules),
    m_log(f_log),
    m_services(f_services)
{}

QString Actions::serviceId() const { return QStringLiteral("akashi.actions"); }
ServiceVersion Actions::serviceVersion() const { return {1, 0, 0}; }

void Actions::unregisterAll(const QString &f_owner_id)
{
    removeOwnedFromLists(m_changes, f_owner_id);
    removeOwnedFromLists(m_checks, f_owner_id);
    removeOwnedFromLists(m_views, f_owner_id);
    removeOwnedFromLists(m_dones, f_owner_id);
}

QStringList Actions::names() const
{
    QStringList l_names = m_known.keys();
    l_names.sort();
    return l_names;
}

template <typename Function>
bool Actions::addHook(Hooks<Function> &f_hooks, const QString &f_action, int f_order, Function f_function, const QString &f_owner)
{
    if (!f_function || !m_known.contains(f_action)) {
        return false;
    }
    insertByOrder(f_hooks[f_action], Hook<Function>{f_order, std::move(f_function), f_owner, ++m_last_hook_id});
    return true;
}

bool Actions::addChange(const QString &f_action, int f_order, ActionChange f_function, const QString &f_owner)
{
    return addHook(m_changes, f_action, f_order, std::move(f_function), f_owner);
}

bool Actions::addCheck(const QString &f_action, int f_order, ActionCheck f_function, const QString &f_owner)
{
    return addHook(m_checks, f_action, f_order, std::move(f_function), f_owner);
}

bool Actions::addView(const QString &f_action, int f_order, ActionView f_function, const QString &f_owner)
{
    return addHook(m_views, f_action, f_order, std::move(f_function), f_owner);
}

bool Actions::addDone(const QString &f_action, int f_order, ActionDone f_function, const QString &f_owner)
{
    return addHook(m_dones, f_action, f_order, std::move(f_function), f_owner);
}

static Refusal reportFailure(const QString &f_plugin, const QString &f_action, const QString &f_error)
{
    qCCritical(akashiPlugins).noquote() << "The plugin" << f_plugin << "failed in" << f_action + ":" << f_error;
    return QStringLiteral("The plugin %1 failed, so this was not done.").arg(f_plugin);
}

// The one place that expects exceptions: a plugin can be built from anything.
static Refusal callPlugin(const QString &f_plugin, const QString &f_action, const std::function<Refusal()> &f_call)
{
    QString l_error = QStringLiteral("unknown error");
    try {
        return f_call();
    } catch (const std::exception &l_exception) {
        l_error = QString::fromUtf8(l_exception.what());
    } catch (...) {
    }
    return reportFailure(f_plugin, f_action, l_error);
}

// A plugin can add and remove functions while it is called, or be stopped. So
// this walks a copy, and leaves out what is not registered anymore.
template <typename Function>
Refusal Actions::callEach(const Hooks<Function> &f_hooks, const QString &f_action, const std::function<Refusal(const Hook<Function> &)> &f_call, bool f_calls_all)
{
    const QList<Hook<Function>> l_hooks = f_hooks.value(f_action);
    for (const Hook<Function> &l_hook : l_hooks) {
        const QList<Hook<Function>> l_registered = f_hooks.value(f_action);
        if (std::none_of(l_registered.begin(), l_registered.end(), [&](const Hook<Function> &f_other) { return f_other.id == l_hook.id; })) {
            continue;
        }
        const Refusal l_refusal = callPlugin(l_hook.owner_id, f_action, [&] { return f_call(l_hook); });
        if (l_refusal && !f_calls_all) {
            return l_refusal;
        }
    }
    return std::nullopt;
}

Outcome Actions::perform(const Actor &f_actor, int f_area_id, const QString &f_action, const QVariantMap &f_values) const
{
    const auto l_function = m_known.value(f_action);
    return l_function ? l_function(f_actor, f_area_id, f_values) : Outcome{false, QStringLiteral("There is no action called %1.").arg(f_action)};
}

Outcome Actions::runValues(const ActionKind &f_kind, const Actor &f_actor, int f_area_id, const ActionValues &f_values,
                           const ActionPermission &f_permission, const std::function<Refusal(Action &)> &f_change, const PacketMaker &f_packets, const ActionReceivers &f_receives)
{
    Run l_run{.kind = f_kind,
              .info = {f_kind.name, f_actor, f_area_id, f_values.read(), f_values.read()},
              .area = m_world.areaById(f_area_id),
              .identity = m_players.identityById(f_actor.client_identity_id),
              .depth = m_running + m_told_depth};
    if (l_run.depth >= MAX_DEPTH) {
        qCWarning(akashiServer) << "Refused" << f_kind.name << "because too many actions in a row set each other off.";
        return {false, QStringLiteral("Too many things set each other off.")};
    }

    ++m_running;
    const Refusal l_refusal = ask(l_run, f_values, f_permission);
    const Outcome l_outcome = l_refusal ? Outcome{false, *l_refusal} : change(l_run, f_values, f_change, f_packets, f_receives);
    --m_running;
    if (m_running == 0) {
        m_before.clear();
        tellWaiting();
    }
    return l_outcome;
}

Refusal Actions::ask(Run &f_run, const ActionValues &f_values, const ActionPermission &f_permission) const
{
    const std::function<Refusal()> l_steps[] = {
        [&] {
            const Refusal l_refusal = f_run.identity ? f_permission(*f_run.identity) : std::nullopt;
            f_run.info.values = f_values.read();
            return l_refusal;
        },
        [&] { return letPluginsChange(f_run, f_values); },
        [&] { return letPluginsCheck(f_run); },
        [&] { return askRules(f_run); },
        [&] { return letRulesChange(f_run, f_values); },
    };
    for (const auto &l_step : l_steps) {
        if (const Refusal l_missing = findMissing(f_run)) {
            return l_missing;
        }
        if (const Refusal l_refusal = l_step()) {
            return l_refusal;
        }
    }
    return findMissing(f_run);
}

Outcome Actions::change(Run &f_run, const ActionValues &f_values, const std::function<Refusal(Action &)> &f_change, const PacketMaker &f_packets, const ActionReceivers &f_receives)
{
    const qsizetype l_waiting = m_waiting.size();
    const qsizetype l_before = m_before.size();
    // It keeps its place in front of what it sets off.
    m_waiting.append(f_run);
    m_before.append({f_run.area, f_run.area->state(), f_run.identity, f_run.identity ? f_run.identity->state() : ClientIdentity::State()});

    Action l_action(*f_run.area);
    Refusal l_refusal = f_change(l_action);
    if (!l_refusal) {
        f_run.other_area = l_action.m_other_area;
        // The actor shows which character they have now.
        if (f_run.identity && f_run.identity->character() != m_before[l_before].identity_state.character) {
            f_run.info.actor = f_run.identity->actor();
        }
        l_refusal = makePackets(f_run, f_values, f_packets, f_receives);
    }
    if (!l_refusal) {
        f_run.log = l_action.m_log;
        f_run.afterwards = l_action.m_afterwards;
        m_waiting[l_waiting] = f_run;
        return {true, l_action.m_answer};
    }

    while (m_before.size() > l_before) {
        const Before l_last = m_before.takeLast();
        if (isThere(l_last.area)) {
            l_last.area->restore(l_last.state);
            // Whoever has left meanwhile must not come back as a CM, because
            // the next player gets their id.
            const QList<int> l_known = l_last.area->owners() + l_last.area->invited();
            for (const int l_id : l_known) {
                if (!m_players.identityById(l_id)) {
                    l_last.area->removeOwner(l_id);
                    l_last.area->uninvite(l_id);
                }
            }
        }
        // Whoever has left meanwhile stays away.
        if (l_last.identity && m_players.identityById(l_last.identity->id()) == l_last.identity) {
            l_last.identity->restore(l_last.identity_state);
        }
    }
    m_waiting.resize(l_waiting);
    return {false, *l_refusal};
}

Refusal Actions::findMissing(const Run &f_run) const
{
    const Actor &l_actor = f_run.info.actor;
    const bool l_player_is_there = !l_actor.isPlayer() || (f_run.identity && m_players.identityById(l_actor.client_identity_id) == f_run.identity);
    return isThere(f_run.area) && l_player_is_there ? std::nullopt : Refusal(QStringLiteral("The area or the player is not there anymore."));
}

// Somebody who is still connecting is in no area, although their area id is 0.
static bool isIn(const ClientIdentity &f_identity, const Area &f_area)
{
    return f_area.identities().contains(f_identity.id());
}

// A removed area lives on until the server has nothing else to do, so a
// pointer to it says nothing.
bool Actions::isThere(const Area *f_area) const
{
    return f_area && m_world.areaById(f_area->id()) == f_area;
}

bool Actions::isInvolved(const Run &f_run, const ClientIdentity &f_identity) const
{
    return isIn(f_identity, *f_run.area) || (isThere(f_run.other_area) && isIn(f_identity, *f_run.other_area));
}

Refusal Actions::letPluginsChange(Run &f_run, const ActionValues &f_values) const
{
    return callEach<ActionChange>(m_changes, f_run.info.action, [&](const Hook<ActionChange> &f_change) -> Refusal {
        QVariantMap l_values = f_run.info.values;
        f_change.function(f_run.info, l_values);
        if (!f_values.write(l_values)) {
            return reportFailure(f_change.owner_id, f_run.info.action, QStringLiteral("it gave values that this cannot have"));
        }
        f_run.info.values = f_values.read();
        return std::nullopt;
    });
}

Refusal Actions::letPluginsCheck(const Run &f_run) const
{
    return callEach<ActionCheck>(m_checks, f_run.info.action, [&](const Hook<ActionCheck> &f_check) { return f_check.function(f_run.info); });
}

// What the old rules and observers get to see.
// Before something is said, char_name is the character that it names. Afterwards
// it is always the one the player has.
static RuleContext ruleContext(const ActionKind &f_kind, const ActionInfo &f_info, const Area &f_area, ServiceRegistry *f_services, bool f_has_happened)
{
    RuleContext l_context;
    l_context.client_session_id = f_info.actor.client_session_id;
    l_context.client_identity_id = f_info.actor.client_identity_id;
    l_context.area_id = f_info.area_id;
    l_context.floor_id = f_area.floorId();
    l_context.services = f_services;
    l_context.payload = f_kind.rule_values;
    l_context.payload.insert(f_info.values);
    if (f_info.actor.isPlayer()) {
        l_context.payload.insert(QStringLiteral("client_session_id"), f_info.actor.client_session_id);
        l_context.payload.insert(QStringLiteral("client_identity_id"), f_info.actor.client_identity_id);
        if (f_has_happened || !l_context.payload.contains(QStringLiteral("char_name"))) {
            l_context.payload.insert(QStringLiteral("char_name"), f_info.actor.character);
        }
        l_context.payload.insert(QStringLiteral("ooc_name"), f_info.actor.ooc_name);
        if (f_kind.tells_ipid) {
            l_context.payload.insert(QStringLiteral("ipid"), f_info.actor.ipid);
        }
    }
    return l_context;
}

Refusal Actions::askRules(const Run &f_run) const
{
    if (!f_run.identity || f_run.kind.rule.isEmpty()) {
        return std::nullopt;
    }
    const Area &l_area = *f_run.area;
    const Floor *l_floor = m_world.floorById(l_area.floorId());
    const RuleVerdict l_verdict = RuleRegistry::checkBefore(f_run.kind.rule, ruleContext(f_run.kind, f_run.info, l_area, m_services, false), l_area.beforeRules(),
                                                            l_floor ? l_floor->before_rules : QVector<BeforeRuleEntry>());
    return l_verdict.allowed ? std::nullopt : Refusal(l_verdict.reason);
}

Refusal Actions::letRulesChange(Run &f_run, const ActionValues &f_values) const
{
    if (!f_run.identity || f_run.kind.rule.isEmpty()) {
        return std::nullopt;
    }
    const Area &l_area = *f_run.area;
    const Floor *l_floor = m_world.floorById(l_area.floorId());
    const QVariantMap l_changed = RuleRegistry::runTransforms(f_run.kind.rule, ruleContext(f_run.kind, f_run.info, l_area, m_services, false),
                                                              l_area.transformRules(), l_floor ? l_floor->transform_rules : QVector<TransformRuleEntry>());
    QVariantMap l_values = f_run.info.values;
    for (auto it = l_values.begin(); it != l_values.end(); ++it) {
        it.value() = l_changed.value(it.key());
    }
    if (!f_values.write(l_values)) {
        return QStringLiteral("A rule of this area gave values that this cannot have.");
    }
    f_run.info.values = f_values.read();
    return std::nullopt;
}

Refusal Actions::makePackets(Run &f_run, const ActionValues &f_values, const PacketMaker &f_packets, const ActionReceivers &f_receives) const
{
    f_run.info.values = f_values.read();
    f_run.only_area = !f_receives;
    const QList<ClientIdentity *> l_identities = m_players.identities();
    const QList<QPointer<ClientIdentity>> l_receivers(l_identities.begin(), l_identities.end());
    QSet<const ClientSession *> l_reached;
    for (const QPointer<ClientIdentity> &l_identity : l_receivers) {
        if (!l_identity || !(f_receives ? !l_reached.contains(l_identity->session()) && f_receives(*l_identity) : isInvolved(f_run, *l_identity))) {
            continue;
        }
        l_reached.insert(l_identity->session());
        QVariantMap l_seen = f_run.info.values;
        bool l_is_hidden = false;
        const Refusal l_failure = callEach<ActionView>(m_views, f_run.info.action, [&](const Hook<ActionView> &f_view) -> Refusal {
            l_is_hidden = l_is_hidden || !f_view.function(f_run.info, l_identity->id(), l_seen);
            return f_values.accepts(l_seen) ? std::nullopt : reportFailure(f_view.owner_id, f_run.info.action, QStringLiteral("it gave values that this cannot have"));
        });
        if (l_failure) {
            return l_failure;
        }
        if (!l_is_hidden && l_identity) {
            f_run.receivers.append({l_identity, f_packets(l_seen, *l_identity)});
        }
    }
    return findMissing(f_run);
}

void Actions::tellWaiting()
{
    // What somebody starts because he was told goes to the end of the list.
    if (m_told_depth > 0) {
        return;
    }
    while (!m_waiting.isEmpty()) {
        const Run l_next = m_waiting.takeFirst();
        m_told_depth = l_next.depth + 1;
        tell(l_next);
    }
    m_told_depth = 0;
}

void Actions::tell(Run f_run) const
{
    if (isThere(f_run.area)) {
        // Areas are numbered by their place, which may have moved by now.
        f_run.info.area_id = f_run.area->id();
        if (f_run.afterwards) {
            f_run.afterwards();
        }
        for (const Receiver &l_receiver : std::as_const(f_run.receivers)) {
            if (!l_receiver.identity || (f_run.only_area && !isInvolved(f_run, *l_receiver.identity))) {
                continue;
            }
            for (const Packet &l_packet : l_receiver.packets) {
                l_receiver.identity->sendPacket(l_packet);
            }
        }
        writeLog(f_run);
        tellRules(f_run);
    }
    // It has happened, so one plugin that fails does not keep it from the others.
    const auto l_call = [&](const Hook<ActionDone> &f_done) -> Refusal {
        f_done.function(f_run.info);
        return std::nullopt;
    };
    callEach<ActionDone>(m_dones, f_run.info.action, l_call, true);
}

void Actions::writeLog(const Run &f_run) const
{
    if (!f_run.log) {
        return;
    }
    const Actor &l_actor = f_run.info.actor;
    m_log.add(LogEvent{.type = f_run.log->type,
                       .area = f_run.area->name(),
                       .char_name = l_actor.isPlayer() ? l_actor.character + QLatin1Char(' ') + l_actor.showname : l_actor.showname,
                       .ooc_name = l_actor.ooc_name,
                       .ipid = l_actor.ipid,
                       .client_id = l_actor.isPlayer() ? QString::number(l_actor.client_identity_id) : QString(),
                       .message = f_run.log->text});
}

void Actions::tellRules(const Run &f_run) const
{
    if (f_run.kind.rule.isEmpty() || f_run.kind.only_asks) {
        return;
    }
    const Area &l_area = *f_run.area;
    const Floor *l_floor = m_world.floorById(l_area.floorId());
    const RuleContext l_context = ruleContext(f_run.kind, f_run.info, l_area, m_services, true);
    RuleRegistry::runAfter(f_run.kind.rule, l_context, l_area.afterRules(), l_floor ? l_floor->after_rules : QVector<AfterRuleEntry>());
    m_rules.notifyObservers(f_run.kind.rule, l_context);
}

} // namespace akashi
