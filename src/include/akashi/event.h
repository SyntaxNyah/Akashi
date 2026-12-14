#pragma once

#include "akashi_core_export.h"

#include <QMetaProperty>
#include <QObject>
#include <QString>
#include <QVariantMap>

namespace akashi {

// An event is something that has happened and that nobody could refuse. What
// can be refused is an action, see action.h. Area rules and plugins hear of an
// event by its id. They get the values below by their names, and who did it
// and where like with an action.
struct Event
{
    Q_GADGET_EXPORT(AKASHI_CORE_EXPORT)
};

// Somebody is in an area now: they joined, came from another area, or their
// area was loaded again.
struct EnteredAreaEvent : Event
{
    Q_GADGET_EXPORT(AKASHI_CORE_EXPORT)
    Q_PROPERTY(int from_area MEMBER from_area)

  public:
    static inline const QString id = QStringLiteral("entered_area");

    // -1 when they were in none.
    int from_area = -1;
};

// Somebody is not in an area anymore. When the area itself is gone, the event
// has no area.
struct LeftAreaEvent : Event
{
    Q_GADGET_EXPORT(AKASHI_CORE_EXPORT)
    Q_PROPERTY(int to_area MEMBER to_area)

  public:
    static inline const QString id = QStringLiteral("left_area");

    // -1 when they left the server.
    int to_area = -1;
};

struct ModcallEvent : Event
{
    Q_GADGET_EXPORT(AKASHI_CORE_EXPORT)
    Q_PROPERTY(QString area_name MEMBER area_name)
    Q_PROPERTY(QString reason MEMBER reason)

  public:
    static inline const QString id = QStringLiteral("modcall");

    QString area_name;
    QString reason;
};

struct BanIssuedEvent : Event
{
    Q_GADGET_EXPORT(AKASHI_CORE_EXPORT)
    Q_PROPERTY(int ban_id MEMBER ban_id)
    Q_PROPERTY(QString moderator MEMBER moderator)
    Q_PROPERTY(QString target_ipid MEMBER target_ipid)
    Q_PROPERTY(QString duration MEMBER duration)
    Q_PROPERTY(QString reason MEMBER reason)

  public:
    static inline const QString id = QStringLiteral("ban_issued");

    int ban_id = -1;
    QString moderator;
    QString target_ipid;
    QString duration;
    QString reason;
};

struct KickIssuedEvent : Event
{
    Q_GADGET_EXPORT(AKASHI_CORE_EXPORT)
    Q_PROPERTY(QString moderator MEMBER moderator)
    Q_PROPERTY(QString target_ipid MEMBER target_ipid)
    Q_PROPERTY(QString reason MEMBER reason)

  public:
    static inline const QString id = QStringLiteral("kick_issued");

    QString moderator;
    QString target_ipid;
    QString reason;
};

// Somebody is gone for good, after the time they had to reconnect. Whatever
// was kept for them can be thrown away now. The actor is their first character.
struct PlayerDisconnectedEvent : Event
{
    Q_GADGET_EXPORT(AKASHI_CORE_EXPORT)
    Q_PROPERTY(bool was_joined MEMBER was_joined)
    Q_PROPERTY(QString hwid MEMBER hwid)

  public:
    static inline const QString id = QStringLiteral("player_disconnected");

    bool was_joined = false;
    QString hwid;
};

struct ConfigReloadedEvent : Event
{
    Q_GADGET_EXPORT(AKASHI_CORE_EXPORT)

  public:
    static inline const QString id = QStringLiteral("config_reloaded");
};

// The values of an event by their names.
template <typename T>
QVariantMap eventToMap(const T &f_event)
{
    QVariantMap l_map;
    const QMetaObject &l_meta = T::staticMetaObject;
    for (int i = 0; i < l_meta.propertyCount(); ++i) {
        const QMetaProperty l_property = l_meta.property(i);
        l_map.insert(QString::fromLatin1(l_property.name()), l_property.readOnGadget(&f_event));
    }
    return l_map;
}

} // namespace akashi
