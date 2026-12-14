#include "world/rule_registry.h"

#include "akashi/logging_categories.h"
#include "shared/thread_assert.h"

#include <QDebug>

#include <utility>

namespace akashi {

RuleRegistry::RuleRegistry() :
    m_owner_thread(QThread::currentThread())
{}

QString RuleRegistry::serviceId() const { return QStringLiteral("akashi.rules"); }
ServiceVersion RuleRegistry::serviceVersion() const { return {1, 0, 0}; }

void RuleRegistry::unregisterAll(const QString &f_owner_id)
{
    AKASHI_ASSERT_OWNER_THREAD();
    removeOwnedBy(m_rules, f_owner_id);
}

bool RuleRegistry::addFactory(const QString &f_name, Factory f_factory, const QString &f_owner)
{
    AKASHI_ASSERT_OWNER_THREAD();
    const auto l_taken = m_rules.constFind(f_name);
    if (l_taken != m_rules.constEnd()) {
        qCWarning(akashiServer) << "Refused the rule" << f_name << "from" << f_owner << "because" << l_taken->owner_id << "has one of that name.";
        return false;
    }
    const bool l_has_function = std::visit([](const auto &f_make) { return bool(f_make); }, f_factory);
    if (f_name.isEmpty() || !l_has_function) {
        return false;
    }
    m_rules.insert(f_name, {std::move(f_factory), f_owner});
    return true;
}

template <typename Result, typename... Arguments>
static std::function<Result(Arguments...)> whileRegistered(const std::function<Result(Arguments...)> &f_function, const std::weak_ptr<bool> &f_is_registered)
{
    return [f_function, f_is_registered](Arguments... f_arguments) -> Result {
        return f_is_registered.expired() ? Result() : f_function(f_arguments...);
    };
}

RuleFunction RuleRegistry::build(const QString &f_name, const QVariantMap &f_settings) const
{
    AKASHI_ASSERT_OWNER_THREAD();
    const auto l_entry = m_rules.constFind(f_name);
    if (l_entry == m_rules.constEnd()) {
        return {};
    }
    return std::visit([&](const auto &f_make) -> RuleFunction {
        const auto l_function = f_make(f_settings);
        using Function = std::remove_const_t<decltype(l_function)>;
        return l_function ? RuleFunction(std::in_place_type<Function>, whileRegistered(l_function, l_entry->is_registered)) : RuleFunction();
    },
                      l_entry->factory);
}

QStringList RuleRegistry::names() const
{
    AKASHI_ASSERT_OWNER_THREAD();
    QStringList l_names = m_rules.keys();
    l_names.sort();
    return l_names;
}

bool RuleRegistry::knows(const QString &f_name) const
{
    AKASHI_ASSERT_OWNER_THREAD();
    return m_rules.contains(f_name);
}

RuleStep RuleRegistry::stepOf(const QString &f_name) const
{
    AKASHI_ASSERT_OWNER_THREAD();
    return RuleStep(m_rules.value(f_name).factory.index());
}

int RuleRegistry::detach(const QString &f_owner, QVector<AreaRule> &f_rules) const
{
    AKASHI_ASSERT_OWNER_THREAD();
    int l_count = int(f_rules.removeIf([&](const AreaRule &f_rule) { return f_rule.owner_id == f_owner; }));
    for (AreaRule &l_rule : f_rules) {
        if (m_rules.value(l_rule.rule).owner_id == f_owner) {
            l_rule.function = {};
            ++l_count;
        }
    }
    return l_count;
}

} // namespace akashi
