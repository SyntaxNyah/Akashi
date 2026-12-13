#pragma once

#include "akashi_core_export.h"
#include "core/actions.h"

#include <QObject>
#include <QString>

class ServerSettings;

namespace akashi {

struct AKASHI_CORE_EXPORT Notecard
{
    Q_GADGET
    Q_PROPERTY(QString text MEMBER text)

  public:
    QString text; // empty takes the card away
};

struct AKASHI_CORE_EXPORT NotecardReveal
{
    Q_GADGET
    Q_PROPERTY(QString cards MEMBER cards)

  public:
    QString cards = {}; // filled in by the server: what is on them
};

// The cards that players write in secret, until all of them are shown.
class AKASHI_CORE_EXPORT NotecardActions
{
  public:
    NotecardActions(Actions &f_actions, const ServerSettings &f_settings);

    Outcome write(const Actor &f_actor, int f_area_id, Notecard f_card);
    // Shows all of them and clears them.
    Outcome reveal(const Actor &f_actor, int f_area_id, NotecardReveal f_reveal = {});

  private:
    Actions &m_actions;
    const ServerSettings &m_settings;
};

} // namespace akashi
