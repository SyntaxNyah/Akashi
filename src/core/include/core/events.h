// AI-generated: written by Claude.
#pragma once

// Server internals: this can change with any server build. A plugin that
// includes it lists "internals" in its plugin.json and is rebuilt with every
// server.

#include "akashi/action.h"
#include "akashi/event.h"
#include "akashi/service.h"
#include "akashi_core_export.h"
#include "shared/owned_registry.h"

#include <QList>
#include <QString>
#include <QStringList>

#include <concepts>

namespace akashi {

class Area;
class World;

// Tells area rules and plugins of what has happened and nobody could refuse,
// see event.h.
class AKASHI_CORE_EXPORT Events : public Service, public OwnedRegistry
{
  public:
    explicit Events(const World &f_world);

    QString serviceId() const override;
    ServiceVersion serviceVersion() const override;
    void unregisterAll(const QString &f_owner_id) override;

    // The events of the server itself.
    static QStringList names();

    // The lower order comes first. Any name works, because plugins can have
    // events of their own.
    bool addObserver(const QString &f_event, int f_order, ActionDone f_function, const QString &f_owner);

    // f_area is where it happened, if it was in one. Its rules come first.
    void tell(const QString &f_event, const Actor &f_actor, const Area *f_area, const QVariantMap &f_values) const;
    template <std::derived_from<Event> T>
    void tell(const T &f_event, const Actor &f_actor, const Area *f_area = nullptr) const
    {
        tell(T::id, f_actor, f_area, eventToMap(f_event));
    }

  private:
    struct Observer
    {
        QString event;
        int order = 0;
        ActionDone function;
        QString owner_id;
        int id = 0;
    };

    const World &m_world;
    QList<Observer> m_observers;
    int m_last_id = 0;
};

} // namespace akashi
