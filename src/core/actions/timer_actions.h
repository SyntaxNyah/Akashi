#pragma once

#include "akashi_core_export.h"
#include "core/actions.h"

#include <QObject>

class ServerSettings;

namespace akashi {

struct AKASHI_CORE_EXPORT TimerChange
{
    Q_GADGET
    Q_PROPERTY(int timer MEMBER timer)
    Q_PROPERTY(Step step MEMBER step)
    Q_PROPERTY(int milliseconds MEMBER milliseconds)

  public:
    enum class Step
    {
        Set, // and starts it
        Start,
        Pause,
        Hide,
    };
    Q_ENUM(Step)

    int timer = 1; // 1 to 4, or 0 for the one that everybody on the server sees
    Step step = Step::Start;
    int milliseconds = 0; // only for Set
};

// The timers of an area, and the one of the server.
class AKASHI_CORE_EXPORT TimerActions
{
  public:
    TimerActions(Actions &f_actions, World &f_world);

    // Whoever starts this checks that a player may change the server's timer.
    Outcome change(const Actor &f_actor, int f_area_id, TimerChange f_change);

  private:
    Actions &m_actions;
    World &m_world;
};

} // namespace akashi
