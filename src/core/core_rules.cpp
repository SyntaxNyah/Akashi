#include "core/core_rules.h"

#include "akashi/logging_categories.h"
#include "akashi/permissions.h"
#include "core/actions.h"
#include "core/broadcaster.h"
#include "core/character_list.h"
#include "core/client_identity.h"
#include "core/events.h"
#include "core/player_directory.h"
#include "core/server_message.h"
#include "core/server_settings.h"
#include "core/text_filter_registry.h"
#include "packets/text_utils.h"
#include "world/area.h"
#include "world/rule_registry.h"
#include "world/world.h"

#include <QMetaObject>
#include <QMetaProperty>

#include <functional>

namespace akashi {

namespace {

// Who does it. Null when no player does; then the checks have nothing against
// it and nothing is sent.
ClientIdentity *identityOf(const CoreRuleParts &f_parts, const ActionInfo &f_info)
{
    return f_parts.players->identityById(f_info.actor.client_identity_id);
}

Area *areaOf(const CoreRuleParts &f_parts, const ActionInfo &f_info)
{
    return f_parts.world->areaById(f_info.area_id);
}

QString textOf(const QVariantMap &f_map, const QString &f_name, const QString &f_default = {})
{
    return f_map.value(f_name, f_default).toString();
}

bool mayPass(const ClientIdentity *f_identity, const QString &f_bypass)
{
    return !f_bypass.isEmpty() && f_identity && f_identity->canPerform(f_bypass);
}

// --- Checks ---

// Always says no.
ActionCheck block(const CoreRuleParts &, const QVariantMap &f_settings)
{
    const QString l_message = textOf(f_settings, QStringLiteral("message"), QStringLiteral("You cannot do that here."));
    return [l_message](const ActionInfo &) -> Refusal { return l_message; };
}

// Refuses a character that somebody has already: in the area, or with the
// policy unique_on_floor anywhere on the floor. Without a message nobody is
// told why.
ActionCheck checkCharacter(const CoreRuleParts &f_parts, const QVariantMap &f_settings)
{
    const bool l_is_for_floor = textOf(f_settings, QStringLiteral("policy")) == QStringLiteral("unique_on_floor");
    const QString l_message = textOf(f_settings, QStringLiteral("message"));
    return [f_parts, l_is_for_floor, l_message](const ActionInfo &f_info) -> Refusal {
        const int l_character = f_info.values.value(QStringLiteral("character_id"), f_info.actor.character_id).toInt();
        const Area *l_area = areaOf(f_parts, f_info);
        // Without a character nobody is in the way.
        if (!l_area || l_character < 0) {
            return std::nullopt;
        }
        const Floor *l_floor = l_is_for_floor ? f_parts.world->floorById(l_area->floorId()) : nullptr;
        const QVector<int> l_area_ids = l_floor ? l_floor->area_ids : QVector<int>{l_area->id()};
        for (const int l_area_id : l_area_ids) {
            if (f_parts.world->areaById(l_area_id)->charactersTaken().contains(l_character)) {
                return l_message;
            }
        }
        return std::nullopt;
    };
}

// Refuses while a setting of the area is off. Every yes or no property of Area
// can be used, like music_allowed or wtce_allowed.
ActionCheck checkSetting(const CoreRuleParts &f_parts, const QVariantMap &f_settings)
{
    const QString l_setting = textOf(f_settings, QStringLiteral("setting"));
    const QString l_message = textOf(f_settings, QStringLiteral("message"), QStringLiteral("That is disabled in this area."));
    const QString l_bypass = textOf(f_settings, QStringLiteral("bypass"));
    const int l_property = Area::staticMetaObject.indexOfProperty(l_setting.toUtf8().constData());
    if (l_property < 0) {
        qCWarning(akashiConfig) << "The rule check_setting is for the unknown setting" << l_setting << "and will never refuse anything.";
    }
    return [f_parts, l_message, l_bypass, l_property](const ActionInfo &f_info) -> Refusal {
        const Area *l_area = areaOf(f_parts, f_info);
        const bool l_is_on = !l_area || l_property < 0 || Area::staticMetaObject.property(l_property).read(l_area).toBool();
        return l_is_on || mayPass(identityOf(f_parts, f_info), l_bypass) ? std::nullopt : Refusal(l_message);
    };
}

// Refuses blank IC messages where the area does not want them.
ActionCheck checkBlankposting(const CoreRuleParts &f_parts, const QVariantMap &)
{
    return [f_parts](const ActionInfo &f_info) -> Refusal {
        const Area *l_area = areaOf(f_parts, f_info);
        const bool l_is_blank = stripZalgo(textOf(f_info.values, QStringLiteral("message")).trimmed()).isEmpty();
        if (l_is_blank && l_area && !l_area->isBlankpostingAllowed()) {
            return QStringLiteral("Blankposting has been forbidden in this area.");
        }
        return std::nullopt;
    };
}

// Refuses characters that the server does not have, where the area does not
// want them. Another one from the list is fine.
ActionCheck checkIniswap(const CoreRuleParts &f_parts, const QVariantMap &)
{
    return [f_parts](const ActionInfo &f_info) -> Refusal {
        const Area *l_area = areaOf(f_parts, f_info);
        const ClientIdentity *l_identity = identityOf(f_parts, f_info);
        if (!l_area || !l_identity || l_area->isIniswapAllowed()) {
            return std::nullopt;
        }
        const QString l_name = textOf(f_info.values, QStringLiteral("char_name"));
        if (l_name.isEmpty() || l_name.compare(l_identity->character(), Qt::CaseInsensitive) == 0) {
            return std::nullopt;
        }
        const QStringList l_path = l_name.split(QLatin1Char('/'));
        if (!f_parts.characters->names().contains(l_path.first(), Qt::CaseInsensitive) || l_path.contains(QStringLiteral(".."))) {
            return QStringLiteral("Iniswapping is not allowed in this area.");
        }
        return std::nullopt;
    };
}

// Refuses shownames where the area does not want them.
ActionCheck checkShowname(const CoreRuleParts &f_parts, const QVariantMap &)
{
    return [f_parts](const ActionInfo &f_info) -> Refusal {
        const Area *l_area = areaOf(f_parts, f_info);
        const ClientIdentity *l_identity = identityOf(f_parts, f_info);
        if (!l_area || !l_identity || l_area->isShownameAllowed()) {
            return std::nullopt;
        }
        const QString l_showname = stripZalgo(textOf(f_info.values, QStringLiteral("showname")).trimmed());
        const bool l_is_fine = l_showname.isEmpty() || l_showname == l_identity->character();
        return l_is_fine ? std::nullopt : Refusal(QStringLiteral("Shownames are not allowed in this area!"));
    };
}

// Keeps to who may change the evidence of the area.
ActionCheck checkEvidenceAccess(const CoreRuleParts &f_parts, const QVariantMap &)
{
    return [f_parts](const ActionInfo &f_info) -> Refusal {
        const ClientIdentity *l_identity = identityOf(f_parts, f_info);
        return l_identity && !l_identity->canModifyEvidence() ? Refusal(QStringLiteral("You are not allowed to modify the evidence here.")) : std::nullopt;
    };
}

ActionCheck checkBackground(const CoreRuleParts &f_parts, const QVariantMap &)
{
    return [f_parts](const ActionInfo &f_info) -> Refusal {
        const Area *l_area = areaOf(f_parts, f_info);
        const ClientIdentity *l_identity = identityOf(f_parts, f_info);
        const bool l_is_locked = l_area && l_area->isBgLocked() && l_identity && !l_identity->canPerform(permission::change_locked_background);
        return l_is_locked ? Refusal(QStringLiteral("This area's background is locked.")) : std::nullopt;
    };
}

// Refuses /play and the like where only the CM may use them.
ActionCheck checkFreePlay(const CoreRuleParts &f_parts, const QVariantMap &f_settings)
{
    const QString l_message = textOf(f_settings, QStringLiteral("message"), QStringLiteral("Free music play is disabled in this area."));
    const QString l_bypass = textOf(f_settings, QStringLiteral("bypass"));
    return [f_parts, l_message, l_bypass](const ActionInfo &f_info) -> Refusal {
        const Area *l_area = areaOf(f_parts, f_info);
        if (!l_area || l_area->isPlayEnabled() || textOf(f_info.values, QStringLiteral("source")) != QStringLiteral("play")) {
            return std::nullopt;
        }
        const bool l_is_owner = l_area->owners().contains(f_info.actor.client_identity_id);
        return l_is_owner || mayPass(identityOf(f_parts, f_info), l_bypass) ? std::nullopt : Refusal(l_message);
    };
}

// --- Changes ---

// Turns shouts into plain messages where the area does not want them.
ActionChange stripShouts(const CoreRuleParts &f_parts, const QVariantMap &)
{
    return [f_parts](const ActionInfo &f_info, QVariantMap &f_values) {
        const QString l_shout = QStringLiteral("objection_mod");
        const Area *l_area = areaOf(f_parts, f_info);
        if (!l_area || l_area->isShoutAllowed() || textOf(f_values, l_shout) == QStringLiteral("0")) {
            return;
        }
        if (ClientIdentity *l_identity = identityOf(f_parts, f_info)) {
            l_identity->sendServerMessage(QStringLiteral("Shouts have been disabled in this area."));
        }
        f_values[l_shout] = QStringLiteral("0");
    };
}

// A filter that would drop the message leaves it as it is.
void filterMessage(const CoreRuleParts &f_parts, const QString &f_filter, QVariantMap &f_values)
{
    const QString l_message = QStringLiteral("message");
    if (!f_values.contains(l_message)) {
        return;
    }
    if (const auto l_text = f_parts.text_filters->applyFilter(f_filter, textOf(f_values, l_message))) {
        f_values[l_message] = *l_text;
    }
}

// Runs a text filter over the message, whoever says it.
ActionChange applyFilter(const CoreRuleParts &f_parts, const QVariantMap &f_settings)
{
    const QString l_filter = textOf(f_settings, QStringLiteral("filter"));
    if (l_filter.isEmpty()) {
        qCWarning(akashiConfig) << "The rule apply_filter names no filter and will never change anything.";
        return [](const ActionInfo &, QVariantMap &) {};
    }
    return [f_parts, l_filter](const ActionInfo &, QVariantMap &f_values) { filterMessage(f_parts, l_filter, f_values); };
}

// For /medievalmode.
ActionChange applyMedieval(const CoreRuleParts &f_parts, const QVariantMap &)
{
    return [f_parts](const ActionInfo &f_info, QVariantMap &f_values) {
        const Area *l_area = areaOf(f_parts, f_info);
        if (l_area && l_area->isMedievalMode()) {
            filterMessage(f_parts, QStringLiteral("medieval"), f_values);
        }
    };
}

// --- What comes afterwards ---

// Tells the player something, or with the target "area" everybody there.
ActionDone sendMessage(const CoreRuleParts &f_parts, const QVariantMap &f_settings)
{
    const QString l_message = textOf(f_settings, QStringLiteral("message"));
    const bool l_is_for_area = textOf(f_settings, QStringLiteral("target")) == QStringLiteral("area");
    return [f_parts, l_message, l_is_for_area](const ActionInfo &f_info) {
        if (l_message.isEmpty()) {
            return;
        }
        if (l_is_for_area) {
            f_parts.broadcaster->toArea(serverMessage(*f_parts.settings, l_message), f_info.area_id);
        }
        else if (ClientIdentity *l_identity = identityOf(f_parts, f_info)) {
            l_identity->sendServerMessage(l_message);
        }
    };
}

// For left_area: an invitation counts only once. The CM needs none.
ActionDone revokeInvite(const CoreRuleParts &f_parts, const QVariantMap &)
{
    return [f_parts](const ActionInfo &f_info) {
        Area *l_area = areaOf(f_parts, f_info);
        const int l_id = f_info.actor.client_identity_id;
        if (l_area && !l_area->owners().contains(l_id)) {
            l_area->uninvite(l_id);
        }
    };
}

} // namespace

void addCoreRules(const CoreRuleParts &f_parts, RuleRegistry &f_rules)
{
    const auto l_add = [&]<typename Function>(const QString &f_name, Function (*f_make)(const CoreRuleParts &, const QVariantMap &)) {
        f_rules.add(f_name, RuleFactory<Function>(std::bind_front(f_make, f_parts)), QStringLiteral("core"));
    };
    l_add(QStringLiteral("block"), &block);
    l_add(QStringLiteral("check_character"), &checkCharacter);
    l_add(QStringLiteral("check_setting"), &checkSetting);
    l_add(QStringLiteral("check_blankposting"), &checkBlankposting);
    l_add(QStringLiteral("check_iniswap"), &checkIniswap);
    l_add(QStringLiteral("check_showname"), &checkShowname);
    l_add(QStringLiteral("check_evidence_access"), &checkEvidenceAccess);
    l_add(QStringLiteral("check_background"), &checkBackground);
    l_add(QStringLiteral("check_free_play"), &checkFreePlay);
    l_add(QStringLiteral("strip_shouts"), &stripShouts);
    l_add(QStringLiteral("apply_filter"), &applyFilter);
    l_add(QStringLiteral("apply_medieval"), &applyMedieval);
    l_add(QStringLiteral("send_message"), &sendMessage);
    l_add(QStringLiteral("revoke_invite"), &revokeInvite);
}

Refusal ruleProblem(const RuleRegistry &f_rules, const Actions &f_actions, const QString &f_action, const QString &f_rule)
{
    if (!f_rules.knows(f_rule)) {
        return QStringLiteral("There is no rule named %1.").arg(f_rule);
    }
    if (f_actions.names().contains(f_action)) {
        return std::nullopt;
    }
    const bool l_is_event = Events::names().contains(f_action);
    if (f_rules.stepOf(f_rule) != RuleStep::Done) {
        return l_is_event ? QStringLiteral("%1 is an event, so a rule cannot refuse or change it like %2 does.").arg(f_action, f_rule)
                          : QStringLiteral("There is no action named %1.").arg(f_action);
    }
    return l_is_event ? std::nullopt : Refusal(QStringLiteral("The server has no action or event named %1, so the rule only counts when a plugin has one.").arg(f_action));
}

void warnAboutRules(World &f_world, const RuleRegistry &f_rules, const Actions &f_actions)
{
    const auto l_look_at = [&](const QVector<AreaRule> &f_attached, const QString &f_place) {
        for (const AreaRule &l_rule : f_attached) {
            if (const Refusal l_problem = ruleProblem(f_rules, f_actions, l_rule.action, l_rule.rule)) {
                qCWarning(akashiConfig).noquote() << "The rule" << l_rule.rule << "for" << l_rule.action << "in" << f_place + ":" << *l_problem;
            }
        }
    };
    for (const Floor &l_floor : std::as_const(f_world.floors())) {
        l_look_at(l_floor.rules, l_floor.name);
    }
    for (const Area *l_area : f_world.areas()) {
        l_look_at(l_area->rules(), l_area->name());
    }
}

} // namespace akashi
