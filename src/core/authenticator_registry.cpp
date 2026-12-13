#include "core/authenticator_registry.h"

#include "akashi/authenticator_plugin.h"
#include "akashi/logging_categories.h"
#include "shared/thread_assert.h"

#include <QDebug>

#include <utility>

namespace akashi {

AuthenticatorRegistry::AuthenticatorRegistry() :
    m_owner_thread(QThread::currentThread())
{}

QString AuthenticatorRegistry::serviceId() const
{
    return QStringLiteral("akashi.auth");
}

ServiceVersion AuthenticatorRegistry::serviceVersion() const
{
    return {1, 0, 0};
}

bool AuthenticatorRegistry::registerAuthenticator(std::shared_ptr<Authenticator> f_authenticator, const QString &f_owner)
{
    AKASHI_ASSERT_OWNER_THREAD();
    if (!f_authenticator) {
        return false;
    }
    // A system id registers once; a duplicate would silently swap the
    // system the config names while the id stays in the first owner's
    // unregisterAll sweep.
    const QString l_id = f_authenticator->systemId();
    if (const Entry *l_existing = findEntry(l_id)) {
        qCWarning(akashiServer) << "Refused authenticator" << l_id << "from" << f_owner
                                << "- the id is already registered by" << l_existing->owner_id;
        return false;
    }
    m_entries.append({std::move(f_authenticator), f_owner});
    return true;
}

void AuthenticatorRegistry::unregisterAll(const QString &f_owner)
{
    AKASHI_ASSERT_OWNER_THREAD();
    const Entry *l_active = findEntry(m_active_id);
    if (l_active && l_active->owner_id == f_owner) {
        qCWarning(akashiPlugins) << "The authentication system" << m_active_id << "left with its plugin; nobody can log in until it is back";
    }
    removeOwnedBy(m_entries, f_owner);

    QList<OpenLogin> l_ended;
    for (auto it = m_open_logins->entries.begin(); it != m_open_logins->entries.end();) {
        if (it.value().owner_id == f_owner) {
            l_ended.append(it.value());
            it = m_open_logins->entries.erase(it);
        }
        else {
            ++it;
        }
    }
    for (const OpenLogin &l_login : std::as_const(l_ended)) {
        AuthOutcome l_outcome;
        l_outcome.kind = AuthOutcome::Kind::Unavailable;
        l_outcome.message = QStringLiteral("The login system was stopped. Please try again later.");
        l_login.done(l_outcome);
    }
}

const AuthenticatorRegistry::Entry *AuthenticatorRegistry::findEntry(const QString &f_id) const
{
    for (const Entry &l_entry : m_entries) {
        if (l_entry.authenticator->systemId() == f_id) {
            return &l_entry;
        }
    }
    return nullptr;
}

bool AuthenticatorRegistry::hasSystem(const QString &f_id) const
{
    AKASHI_ASSERT_OWNER_THREAD();
    return findEntry(f_id) != nullptr;
}

bool AuthenticatorRegistry::setActive(const QString &f_id)
{
    AKASHI_ASSERT_OWNER_THREAD();
    if (!findEntry(f_id)) {
        return false;
    }
    m_active_id = f_id;
    return true;
}

QString AuthenticatorRegistry::activeId() const
{
    return m_active_id;
}

void AuthenticatorRegistry::authenticate(const AuthRequest &f_request, std::function<void(const AuthOutcome &)> f_done)
{
    AKASHI_ASSERT_OWNER_THREAD();
    const Entry *l_entry = findEntry(m_active_id);
    if (!l_entry) {
        AuthOutcome l_outcome;
        l_outcome.kind = AuthOutcome::Kind::Unavailable;
        l_outcome.message = QStringLiteral("Logging in is not possible right now.");
        f_done(l_outcome);
        return;
    }

    const quint64 l_id = ++m_open_logins->last_id;
    m_open_logins->entries.insert(l_id, {l_entry->owner_id, std::move(f_done)});
    // Held for the call: the answer may come at once and stop the plugin.
    const std::shared_ptr<Authenticator> l_authenticator = l_entry->authenticator;
    const std::weak_ptr<OpenLogins> l_open_logins = m_open_logins;
    l_authenticator->authenticate(f_request, [l_open_logins, l_id](const AuthOutcome &f_outcome) {
        const auto l_logins = l_open_logins.lock();
        const auto l_login = l_logins ? l_logins->entries.constFind(l_id) : QHash<quint64, OpenLogin>::const_iterator();
        // Answered already, by an earlier call or by unregisterAll.
        if (!l_logins || l_login == l_logins->entries.constEnd()) {
            return;
        }
        l_logins->entries.take(l_id).done(f_outcome);
    });
}

QString AuthenticatorRegistry::pluginInterface() const
{
    return QStringLiteral(AkashiAuthenticatorPlugin_iid);
}

bool AuthenticatorRegistry::addPlugin(QObject *f_plugin, PluginContext &f_context)
{
    auto *l_plugin = qobject_cast<AuthenticatorPlugin *>(f_plugin);
    return l_plugin && registerAuthenticator(l_plugin->createAuthenticator(static_cast<ServerPluginContext &>(f_context)), f_context.pluginId());
}

QStringList AuthenticatorRegistry::removePlugin(const QString &f_plugin_id)
{
    QList<std::weak_ptr<Authenticator>> l_removed;
    for (const Entry &l_entry : std::as_const(m_entries)) {
        if (l_entry.owner_id == f_plugin_id) {
            l_removed.append(l_entry.authenticator);
        }
    }
    unregisterAll(f_plugin_id);

    QStringList l_still_used;
    for (const std::weak_ptr<Authenticator> &l_authenticator : std::as_const(l_removed)) {
        if (!l_authenticator.expired()) {
            l_still_used.append(QStringLiteral("its authentication system"));
        }
    }
    return l_still_used;
}

} // namespace akashi
