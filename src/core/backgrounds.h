#pragma once

#include "core/actions.h"

#include <QObject>

class ServerContext;

namespace akashi {

struct Background
{
    Q_GADGET
    Q_PROPERTY(QString background MEMBER background)

  public:
    QString background;
};

// Changes what an area looks like.
class Backgrounds
{
  public:
    explicit Backgrounds(ServerContext &f_server);

    Outcome change(const Actor &f_actor, int f_area_id, Background f_new);

  private:
    ServerContext &m_server;
};

} // namespace akashi
