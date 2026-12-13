#pragma once

// Server internals: this can change with any server build. A plugin that
// includes it lists "internals" in its plugin.json and is rebuilt with every
// server.

#include "akashi/action.h"
#include "akashi/service.h"
#include "akashi_core_export.h"
#include "core/client_identity.h"
#include "protocol/packet.h"
#include "shared/owned_registry.h"
#include "world/area.h"

#include <QHash>
#include <QMetaObject>
#include <QMetaProperty>
#include <QPointer>

#include <functional>
#include <type_traits>

namespace akashi {

class Log;
class PlayerDirectory;
class RuleRegistry;
class ServiceRegistry;
class World;

// What is fixed about an action.
struct ActionKind
{
    // What plugins call it.
    QString name;
    // The event whose area rules are asked before a player does it. Afterwards
    // the rules and observers of the same event are told, unless it only asks.
    QString rule = {};
    bool only_asks = false;
    // The event carries the IPID of the player.
    bool tells_ipid = false;
    // What the event says besides the values.
    QVariantMap rule_values = {};
};

// The entry of an action in the server log.
struct ActionLog
{
    QString type;
    QString text;
};

// What came of an action.
struct Outcome
{
    bool is_done = false;
    // For the one who asked: why it was not done, or the answer if it has one.
    QString text;
};

// Says why a player may not do something. The server and plugins are not asked.
using ActionPermission = std::function<Refusal(const ClientIdentity &f_identity)>;
AKASHI_CORE_EXPORT Refusal noPermissionNeeded(const ClientIdentity &f_identity);

// Picks who is told, out of everyone on the server. Somebody with several
// identities is told once.
using ActionReceivers = std::function<bool(const ClientIdentity &f_identity)>;

// The values of an action, whatever their type. The properties of the type are
// what plugins see and change; an enum is a word to them, like "play".
struct AKASHI_CORE_EXPORT ActionValues
{
    const QMetaObject *meta;
    void *values;

    QVariantMap read() const;
    // False for an unknown name or something that cannot be converted.
    bool accepts(const QVariantMap &f_values) const { return convert(f_values).has_value(); }
    // Writes all of them, or nothing and false if it does not accept them.
    bool write(const QVariantMap &f_values) const;

  private:
    std::optional<QList<std::pair<QMetaProperty, QVariant>>> convert(const QVariantMap &f_values) const;
};

// What an action works with while it changes the area.
class AKASHI_CORE_EXPORT Action
{
  public:
    explicit Action(Area &f_area) :
        m_area(f_area) {}

    Area &area() const { return m_area; }
    // Puts it in the server log.
    void log(const QString &f_type, const QString &f_text) { m_log = ActionLog{f_type, f_text}; }
    // Those in this area are told too, like where somebody comes from.
    void tellAlso(Area &f_area) { m_other_area = &f_area; }
    // For what cannot be put back, like starting the jukebox. It is called
    // when the action can no longer fail, right before everybody is told.
    void afterwards(const std::function<void()> &f_function) { m_afterwards = f_function; }
    // Says something to the one who asked, although it was done.
    void answer(const QString &f_text) { m_answer = f_text; }

  private:
    friend class Actions;
    Area &m_area;
    QPointer<Area> m_other_area;
    std::optional<ActionLog> m_log;
    std::function<void()> m_afterwards;
    QString m_answer;
};

// For an action that the players in the area do not need to hear of.
inline constexpr auto nobodyIsTold = [](const auto &, const ClientIdentity &) { return QList<Packet>(); };

// The one way to change something in an area. The actions themselves are
// ordinary functions that call run(), like MusicActions::play().
class AKASHI_CORE_EXPORT Actions : public Service, public OwnedRegistry
{
  public:
    Actions(World &f_world, const PlayerDirectory &f_players, RuleRegistry &f_rules, Log &f_log, ServiceRegistry *f_services);

    QString serviceId() const override;
    ServiceVersion serviceVersion() const override;
    void unregisterAll(const QString &f_owner_id) override;

    // Does an action, completely or not at all:
    //  1. the player needs the permission. Here the text filters of the player
    //     run too, so f_permission may already change f_values;
    //  2. plugins change the values, and f_values has the new ones;
    //  3. plugins and the area rules may refuse it, then the area rules may
    //     change the values;
    //  4. f_change checks the values and changes the area, or returns why not;
    //  5. f_packets makes what a client in the area is sent, with the values
    //     that this client may see. f_receives picks others than those in the
    //     area.
    // When one of these refuses or fails, the area and the player go back to
    // how they were.
    // Only then the clients, the log, the rules and the plugins are told.
    //
    // All functions are called before run() returns, so they can use
    // everything around them.
    //
    // An action that is started while another one runs is done at once, but
    // told after that one, so that everybody hears of them in order. If the
    // outer one fails in step 4 or 5, what it started there is taken back too.
    template <typename T>
    Outcome run(const ActionKind &f_kind, const Actor &f_actor, int f_area_id, T &f_values, const ActionPermission &f_permission,
                const std::function<Refusal(Action &f_action)> &f_change,
                const std::type_identity_t<std::function<QList<Packet>(const T &f_seen, const ClientIdentity &f_receiver)>> &f_packets,
                const ActionReceivers &f_receives = {})
    {
        const auto l_packets = [&](const QVariantMap &f_seen, const ClientIdentity &f_receiver) {
            T l_seen = f_values;
            ActionValues{&T::staticMetaObject, &l_seen}.write(f_seen);
            return f_packets(l_seen, f_receiver);
        };
        return runValues(f_kind, f_actor, f_area_id, {&T::staticMetaObject, &f_values}, f_permission, f_change, l_packets, f_receives);
    }

    // Starts an action by its name.
    Outcome perform(const Actor &f_actor, int f_area_id, const QString &f_action, const QVariantMap &f_values) const;

    // Makes an action known by its name. T holds its values and has Q_GADGET.
    template <typename T>
    void add(const ActionKind &f_kind, const std::function<Outcome(const Actor &, int, T)> &f_function)
    {
        m_known.insert(f_kind.name, [name = f_kind.name, f_function](const Actor &f_actor, int f_area_id, const QVariantMap &f_values) -> Outcome {
            T l_values;
            const ActionValues l_access{&T::staticMetaObject, &l_values};
            if (!l_access.write(f_values)) {
                return {false, QStringLiteral("The action %1 takes only: %2.").arg(name, l_access.read().keys().join(QStringLiteral(", ")))};
            }
            return f_function(f_actor, f_area_id, l_values);
        });
    }
    QStringList names() const;

    // The lower order comes first. False when no action has that name.
    bool addChange(const QString &f_action, int f_order, ActionChange f_function, const QString &f_owner);
    bool addCheck(const QString &f_action, int f_order, ActionCheck f_function, const QString &f_owner);
    bool addView(const QString &f_action, int f_order, ActionView f_function, const QString &f_owner);
    bool addDone(const QString &f_action, int f_order, ActionDone f_function, const QString &f_owner);

  private:
    template <typename Function>
    struct Hook
    {
        int order = 0;
        Function function;
        QString owner_id;
        int id = 0;
    };
    template <typename Function>
    using Hooks = QHash<QString, QList<Hook<Function>>>;

    using PacketMaker = std::function<QList<Packet>(const QVariantMap &f_seen, const ClientIdentity &f_receiver)>;

    struct Receiver
    {
        QPointer<ClientIdentity> identity;
        QList<Packet> packets;
    };

    // An action on its way through the steps. A plugin can do anything while it
    // is asked, so the area and the client may be gone afterwards.
    struct Run
    {
        ActionKind kind;
        ActionInfo info;
        QPointer<Area> area;
        // Null when it concerns only one area.
        QPointer<Area> other_area;
        // Null when the server or a plugin does it.
        QPointer<ClientIdentity> identity;
        // How many actions led to this one.
        int depth = 0;
        QList<Receiver> receivers;
        // They have to be in the area still when they are told.
        bool only_area = true;
        std::optional<ActionLog> log;
        std::function<void()> afterwards;
    };

    struct Before
    {
        QPointer<Area> area;
        Area::State state;
        // Null when the server or a plugin does it.
        QPointer<ClientIdentity> identity;
        ClientIdentity::State identity_state;
    };

    template <typename Function>
    bool addHook(Hooks<Function> &f_hooks, const QString &f_action, int f_order, Function f_function, const QString &f_owner);
    // Calls the functions registered for an action. One that refuses or fails
    // ends it, unless all have to be called.
    template <typename Function>
    static Refusal callEach(const Hooks<Function> &f_hooks, const QString &f_action, const std::function<Refusal(const Hook<Function> &)> &f_call, bool f_calls_all = false);

    Outcome runValues(const ActionKind &f_kind, const Actor &f_actor, int f_area_id, const ActionValues &f_values,
                      const ActionPermission &f_permission, const std::function<Refusal(Action &)> &f_change, const PacketMaker &f_packets, const ActionReceivers &f_receives);

    // Steps 1 to 3.
    Refusal ask(Run &f_run, const ActionValues &f_values, const ActionPermission &f_permission) const;
    Refusal letPluginsChange(Run &f_run, const ActionValues &f_values) const;
    Refusal letPluginsCheck(const Run &f_run) const;
    Refusal askRules(const Run &f_run) const;
    Refusal letRulesChange(Run &f_run, const ActionValues &f_values) const;
    // Steps 4 and 5.
    Outcome change(Run &f_run, const ActionValues &f_values, const std::function<Refusal(Action &)> &f_change, const PacketMaker &f_packets, const ActionReceivers &f_receives);
    Refusal makePackets(Run &f_run, const ActionValues &f_values, const PacketMaker &f_packets, const ActionReceivers &f_receives) const;

    Refusal findMissing(const Run &f_run) const;
    bool isInvolved(const Run &f_run, const ClientIdentity &f_identity) const;
    bool isThere(const Area *f_area) const;

    void tellWaiting();
    void tell(Run f_run) const;
    void writeLog(const Run &f_run) const;
    void tellRules(const Run &f_run) const;

    World &m_world;
    const PlayerDirectory &m_players;
    RuleRegistry &m_rules;
    Log &m_log;
    ServiceRegistry *m_services;

    QHash<QString, std::function<Outcome(const Actor &, int, const QVariantMap &)>> m_known;
    Hooks<ActionChange> m_changes;
    Hooks<ActionCheck> m_checks;
    Hooks<ActionView> m_views;
    Hooks<ActionDone> m_dones;
    int m_last_hook_id = 0;

    // Actions that nobody was told about yet.
    QList<Run> m_waiting;
    // How the areas and players were before the actions that can still be taken back.
    QList<Before> m_before;
    // How many actions are being done right now, one started by the other. The
    // outermost one also tells everybody of all of them.
    int m_running = 0;
    // How many actions lead to one that starts now, because somebody was told.
    int m_told_depth = 0;
};

} // namespace akashi
