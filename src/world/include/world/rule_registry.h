#pragma once

// Server internals: this can change with any server build. A plugin that
// includes it lists "internals" in its plugin.json and is rebuilt with every
// server.

#include "akashi/area_rule.h"
#include "akashi/service.h"
#include "akashi_core_export.h"
#include "shared/owned_registry.h"

#include <QHash>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>

#include <memory>
#include <utility>
#include <variant>

class QThread;

namespace akashi {

// The step of an action that a rule joins, see action.h.
enum class RuleStep
{
    Change,
    Check,
    Done,
};

// The rules that can be attached to areas and floors, by their names. Areas and
// floors hold the attached ones themselves.
class AKASHI_CORE_EXPORT RuleRegistry : public Service, public OwnedRegistry
{
  public:
    RuleRegistry();

    QString serviceId() const override;
    ServiceVersion serviceVersion() const override;
    void unregisterAll(const QString &f_owner_id) override;

    // False when the name is empty or taken. The first owner keeps it.
    template <typename Function>
    bool add(const QString &f_name, RuleFactory<Function> f_factory, const QString &f_owner)
    {
        return addFactory(f_name, Factory(std::in_place_type<RuleFactory<Function>>, std::move(f_factory)), f_owner);
    }

    // Empty when there is no such rule. Once its plugin is stopped, the function
    // does nothing.
    RuleFunction build(const QString &f_name, const QVariantMap &f_settings) const;

    QStringList names() const;
    bool knows(const QString &f_name) const;
    // Only for a known rule.
    RuleStep stepOf(const QString &f_name) const;

    // Takes the code of a plugin out of attached rules. Those that it attached
    // itself go. Those that others attached wait for the plugin to come back.
    // Returns how many there were.
    int detach(const QString &f_owner, QVector<AreaRule> &f_rules) const;

  private:
    // In the order of RuleStep.
    using Factory = std::variant<RuleFactory<ActionChange>, RuleFactory<ActionCheck>, RuleFactory<ActionDone>>;
    bool addFactory(const QString &f_name, Factory f_factory, const QString &f_owner);

    struct Entry
    {
        Factory factory;
        QString owner_id;
        // Goes with the entry. The functions made by the factory look at it.
        std::shared_ptr<bool> is_registered = std::make_shared<bool>(true);
    };

    QHash<QString, Entry> m_rules;
    QThread *m_owner_thread;
};

} // namespace akashi
