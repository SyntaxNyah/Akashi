#pragma once

// Server internals: this can change with any server build. A plugin that
// includes it lists "internals" in its plugin.json and is rebuilt with every
// server.

#include "akashi/authenticator.h"
#include "akashi/service.h"
#include "akashi_core_export.h"
#include "plugins/plugin_consumer.h"
#include "shared/owned_registry.h"

#include <QHash>
#include <QList>
#include <QString>

#include <functional>
#include <memory>

class QThread;

namespace akashi {

// Every authentication system the server has, and the one it runs. The
// systems live here and nowhere else: whoever wants to log somebody in goes
// through authenticate(), so a plugin's system can leave at any time.
class AKASHI_CORE_EXPORT AuthenticatorRegistry : public Service, public OwnedRegistry, public PluginConsumer
{
  public:
    AuthenticatorRegistry();

    QString serviceId() const override;
    ServiceVersion serviceVersion() const override;

    // A system id registers once - a second registration is refused with
    // a warning naming both owners, and the first owner keeps the id.
    bool registerAuthenticator(std::shared_ptr<Authenticator> f_authenticator, const QString &f_owner = {});

    // Logins still open with the owner's systems end as Unavailable.
    void unregisterAll(const QString &f_owner) override;

    bool hasSystem(const QString &f_id) const;

    // Picks the system the server runs. False when there is none with that
    // id. The choice holds while the system is gone: the server never falls
    // back to another one, and a plugin that brings it back is used again.
    bool setActive(const QString &f_id);
    QString activeId() const;

    // Lets the active system decide. f_done runs exactly once, at the latest
    // when the system goes away; without a system the answer is Unavailable.
    void authenticate(const AuthRequest &f_request, std::function<void(const AuthOutcome &)> f_done);

    QString pluginInterface() const override;
    bool addPlugin(QObject *f_plugin, PluginContext &f_context) override;
    QStringList removePlugin(const QString &f_plugin_id) override;

  private:
    struct Entry
    {
        std::shared_ptr<Authenticator> authenticator;
        QString owner_id;
    };

    struct OpenLogin
    {
        QString owner_id;
        std::function<void(const AuthOutcome &)> done;
    };
    struct OpenLogins
    {
        QHash<quint64, OpenLogin> entries;
        quint64 last_id = 0;
    };

    const Entry *findEntry(const QString &f_id) const;

    QList<Entry> m_entries;
    QString m_active_id;
    // Shared with the callbacks the systems hold, which may outlive this.
    std::shared_ptr<OpenLogins> m_open_logins = std::make_shared<OpenLogins>();
    QThread *m_owner_thread;
};

} // namespace akashi
