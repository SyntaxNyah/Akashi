#include "core/actions/timer_actions.h"

#include "core/client_identity.h"
#include "core/client_session.h"
#include "protocol/ao2/judge.h"
#include "world/area.h"
#include "world/world.h"

#include <QTime>

namespace akashi {

static const ActionKind CHANGE_TIMER{.name = QStringLiteral("change_timer")};

TimerActions::TimerActions(Actions &f_actions, World &f_world) :
    m_actions(f_actions),
    m_world(f_world)
{
    m_actions.add<TimerChange>(CHANGE_TIMER, std::bind_front(&TimerActions::change, this));
}

Outcome TimerActions::change(const Actor &f_actor, int f_area_id, TimerChange f_change)
{
    using Step = TimerChange::Step;
    const bool l_is_for_all = f_change.timer == 0;
    Countdown l_new;
    const auto l_change = [&](Action &f_action) -> Refusal {
        // Who may do it and who is told depends on this.
        if ((f_change.timer == 0) != l_is_for_all) {
            return "A timer of the area cannot become the one of the server, or the other way around.";
        }
        Countdown *l_timer = l_is_for_all ? &m_world.timer() : f_action.area().timer(f_change.timer);
        if (!l_timer) {
            return "Invalid timer ID.";
        }
        const QString l_name = "timer " + QString::number(f_change.timer);
        l_new = *l_timer;
        switch (f_change.step) {
        case Step::Set:
            l_new.set(f_change.milliseconds);
            [[fallthrough]];
        case Step::Start:
            if (l_new.remaining() <= 0) {
                return "A timer needs a time like 00:05:00 first.";
            }
            l_new.start();
            f_action.answer(f_change.step == Step::Set ? "Set " + l_name + " to " + QTime(0, 0).addMSecs(f_change.milliseconds).toString("hh:mm:ss") + "." : "Started " + l_name + ".");
            break;
        case Step::Pause:
            l_new.pause();
            f_action.answer("Stopped " + l_name + ".");
            break;
        case Step::Hide:
            l_new.set(0);
            f_action.answer("Hid " + l_name + ".");
            break;
        }
        if (l_is_for_all) {
            // Not part of the area, so it would not be taken back.
            f_action.afterwards([this, l_new] { m_world.timer() = l_new; });
        }
        else {
            *l_timer = l_new;
        }
        return std::nullopt;
    };
    const auto l_packets = [&](const TimerChange &, const ClientIdentity &) -> QList<Packet> {
        const auto l_packet = [&](int f_action, std::optional<qint64> f_milliseconds = {}) {
            ao2::TimerToClient l_timer{.timer = f_change.timer, .action = f_action};
            if (f_milliseconds) {
                l_timer.milliseconds = *f_milliseconds;
            }
            return l_timer.write();
        };
        switch (f_change.step) {
        case Step::Set:
        case Step::Start:
            return {l_packet(ao2::TIMER_SHOW), l_packet(ao2::TIMER_START, l_new.remaining())};
        case Step::Pause:
            return {l_packet(ao2::TIMER_PAUSE, l_new.remaining())};
        case Step::Hide:
            break;
        }
        return {l_packet(ao2::TIMER_HIDE)};
    };
    const ActionReceivers l_everybody = [](const ClientIdentity &f_identity) { return f_identity.session()->isJoined(); };
    return m_actions.run(CHANGE_TIMER, f_actor, f_area_id, f_change, noPermissionNeeded, l_change, l_packets, l_is_for_all ? l_everybody : ActionReceivers());
}

} // namespace akashi
