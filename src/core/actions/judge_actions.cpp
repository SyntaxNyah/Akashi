#include "core/actions/judge_actions.h"

#include "akashi/area_rule.h"
#include "akashi/permissions.h"
#include "core/client_identity.h"
#include "core/player_directory.h"
#include "protocol/ao2/judge.h"
#include "world/area.h"

#include <QTime>

namespace akashi {

// These are functions because the names of the events are not there yet when
// the variables of a file are set up.
static const ActionKind &showSplashKind()
{
    static const ActionKind s_kind{.name = QStringLiteral("show_splash"), .rule = AreaEvents::WtceUsed, .rule_values = {{QStringLiteral("kind"), QStringLiteral("wtce")}}};
    return s_kind;
}
static const ActionKind &changePenaltyKind()
{
    static const ActionKind s_kind{.name = QStringLiteral("change_penalty"), .rule = AreaEvents::WtceUsed, .rule_values = {{QStringLiteral("kind"), QStringLiteral("penalty")}}};
    return s_kind;
}

static Refusal mayUseJudgeControls(const ClientIdentity &f_identity)
{
    if (!f_identity.canTakePart()) {
        return "Spectators are blocked from using the judge controls.";
    }
    return f_identity.canPerform(permission::use_wtce) ? std::nullopt : Refusal("You are blocked from using the judge controls.");
}

static Refusal mayShowSplash(const ClientIdentity &f_identity)
{
    const Refusal l_refusal = mayUseJudgeControls(f_identity);
    // Too soon after the last one, which nobody is told.
    return !l_refusal && !f_identity.isSplashReady() ? Refusal(QString()) : l_refusal;
}

static void writeJudgeLog(Area &f_area, const Actor &f_actor, const QString &f_text)
{
    const QString l_by = f_actor.isPlayer() ? QStringLiteral("[%1] %2 (%3)").arg(QString::number(f_actor.client_identity_id), f_actor.character, f_actor.ipid) : f_actor.showname;
    f_area.appendJudgelog(QStringLiteral("[%1]: %2 %3").arg(QTime::currentTime().toString(QStringLiteral("hh:mm:ss")), l_by, f_text));
}

JudgeActions::JudgeActions(Actions &f_actions, const PlayerDirectory &f_players) :
    m_actions(f_actions),
    m_players(f_players)
{
    m_actions.add<Splash>(showSplashKind(), std::bind_front(&JudgeActions::showSplash, this));
    m_actions.add<Penalty>(changePenaltyKind(), std::bind_front(&JudgeActions::changePenalty, this));
}

Outcome JudgeActions::showSplash(const Actor &f_actor, int f_area_id, Splash f_splash)
{
    const auto l_change = [&](Action &f_action) -> Refusal {
        writeJudgeLog(f_action.area(), f_actor, "WT/CE");
        if (ClientIdentity *l_identity = m_players.identityById(f_actor.client_identity_id)) {
            l_identity->startSplashCooldown();
        }
        return std::nullopt;
    };
    const auto l_packets = [](const Splash &f_seen, const ClientIdentity &) -> QList<Packet> {
        return {ao2::SplashToClient{.splash = f_seen.splash, .variant = f_seen.variant.isEmpty() ? std::nullopt : std::optional(f_seen.variant)}.write()};
    };
    return m_actions.run(showSplashKind(), f_actor, f_area_id, f_splash, mayShowSplash, l_change, l_packets);
}

Outcome JudgeActions::changePenalty(const Actor &f_actor, int f_area_id, Penalty f_penalty)
{
    int l_other_value = 0;
    const auto l_change = [&](Action &f_action) -> Refusal {
        Area &l_area = f_action.area();
        if (f_penalty.bar != 1 && f_penalty.bar != 2) {
            return "There is no such penalty bar.";
        }
        const bool l_is_defence = f_penalty.bar == 1;
        l_area.changeHP(l_is_defence ? Area::Side::DEFENCE : Area::Side::PROSECUTOR, f_penalty.value);
        f_penalty.value = l_is_defence ? l_area.defHP() : l_area.proHP();
        l_other_value = l_is_defence ? l_area.proHP() : l_area.defHP();
        writeJudgeLog(l_area, f_actor, "updated the penalties");
        return std::nullopt;
    };
    const auto l_packets = [&](const Penalty &f_seen, const ClientIdentity &) -> QList<Packet> {
        const bool l_is_defence = f_penalty.bar == 1;
        return {ao2::PenaltyToClient{.bar = 1, .value = l_is_defence ? f_seen.value : l_other_value}.write(),
                ao2::PenaltyToClient{.bar = 2, .value = l_is_defence ? l_other_value : f_seen.value}.write()};
    };
    return m_actions.run(changePenaltyKind(), f_actor, f_area_id, f_penalty, mayUseJudgeControls, l_change, l_packets);
}

} // namespace akashi
