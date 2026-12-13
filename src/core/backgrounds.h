#pragma once

#include "core/actions.h"

#include <QObject>
#include <QStringList>

class ServerSettings;

namespace akashi {

class ConfigStore;
class Music;

struct Background
{
    Q_GADGET
    Q_PROPERTY(QString background MEMBER background)

  public:
    QString background;
};

struct BackgroundSide
{
    Q_GADGET
    Q_PROPERTY(QString side MEMBER side)

  public:
    QString side; // empty lets everybody stand where they want
};

// Changes what an area looks like.
class Backgrounds
{
  public:
    Backgrounds(Actions &f_actions, Music &f_music, ConfigStore &f_config, const ServerSettings &f_settings);

    // The backgrounds an area can have, unless it ignores the list.
    void setNames(const QStringList &f_names) { m_names = f_names; }

    Outcome change(const Actor &f_actor, int f_area_id, Background f_new);
    Outcome changeSide(const Actor &f_actor, int f_area_id, BackgroundSide f_new);

  private:
    Actions &m_actions;
    Music &m_music;
    ConfigStore &m_config;
    const ServerSettings &m_settings;
    QStringList m_names;
};

} // namespace akashi
