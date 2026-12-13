#pragma once

#include "akashi_core_export.h"
#include "core/actions.h"

#include <QObject>
#include <QString>

namespace akashi {

class PlayerDirectory;

// A large text, like "Witness Testimony".
struct AKASHI_CORE_EXPORT Splash
{
    Q_GADGET
    Q_PROPERTY(QString splash MEMBER splash)
    Q_PROPERTY(QString variant MEMBER variant)

  public:
    QString splash;
    QString variant = {}; // which verdict; empty for none
};

struct AKASHI_CORE_EXPORT Penalty
{
    Q_GADGET
    Q_PROPERTY(int bar MEMBER bar)
    Q_PROPERTY(int value MEMBER value)

  public:
    int bar = 0; // 1 defence, 2 prosecution
    int value = 0;
};

// What the judge does. All of it ends up in the judge log.
class AKASHI_CORE_EXPORT JudgeControls
{
  public:
    JudgeControls(Actions &f_actions, const PlayerDirectory &f_players);

    Outcome showSplash(const Actor &f_actor, int f_area_id, Splash f_splash);
    Outcome changePenalty(const Actor &f_actor, int f_area_id, Penalty f_penalty);

  private:
    Actions &m_actions;
    const PlayerDirectory &m_players;
};

} // namespace akashi
