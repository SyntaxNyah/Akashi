// AI-generated: written by Claude.
#include "akashi/authenticator_plugin.h"
#include "core/authenticator_registry.h"
#include "core/server_plugins.h"

#include <QRegularExpression>
#include <QTest>

namespace tests {
namespace unittests {

using namespace akashi;

// Answers at once or, with later set, when the test calls what it got there.
class StubAuthenticator : public Authenticator
{
  public:
    explicit StubAuthenticator(const QString &f_id) :
        m_id(f_id) {}

    QString systemId() const override { return m_id; }

    void authenticate(const AuthRequest &, std::function<void(const AuthOutcome &)> f_done) override
    {
        AuthOutcome l_outcome;
        l_outcome.message = m_id;
        if (later) {
            *later = [f_done, l_outcome] { f_done(l_outcome); };
            return;
        }
        f_done(l_outcome);
    }

    std::function<void()> *later = nullptr;

  private:
    QString m_id;
};

class StubLoginPlugin : public QObject, public AuthenticatorPlugin
{
    Q_OBJECT
    Q_INTERFACES(akashi::AuthenticatorPlugin)

  public:
    std::unique_ptr<Authenticator> createAuthenticator(ServerPluginContext &) override
    {
        auto l_authenticator = std::make_unique<StubAuthenticator>(QStringLiteral("oauth2"));
        l_authenticator->later = later;
        return l_authenticator;
    }

    std::function<void()> *later = nullptr;
};

static PluginInfo loginPluginInfo()
{
    PluginInfo l_info;
    l_info.id = QStringLiteral("test.login");
    return l_info;
}

class tst_AuthenticatorRegistry : public QObject
{
    Q_OBJECT

  private Q_SLOTS:
    void init() { m_answers.clear(); }

    void duplicateIdIsRefusedAndTheOldestWins();
    void onlyAKnownSystemCanBecomeActive();
    void unregisterAllRemovesExactlyThatOwner();
    void loginWithoutASystemIsUnavailable();
    void pluginBringsItsSystem();
    void openLoginsEndWhenThePluginStops();

  private:
    // Logs in and keeps every answer that arrives.
    void logIn(AuthenticatorRegistry &f_registry)
    {
        f_registry.authenticate({}, [this](const AuthOutcome &f_outcome) { m_answers.append(f_outcome); });
    }

    QList<AuthOutcome> m_answers;
};

void tst_AuthenticatorRegistry::duplicateIdIsRefusedAndTheOldestWins()
{
    AuthenticatorRegistry l_registry;
    QVERIFY(l_registry.registerAuthenticator(std::make_shared<StubAuthenticator>(QStringLiteral("oauth2")), QStringLiteral("plugin-one")));

    // The refusal names both the refused owner and the one that keeps the id.
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("plugin-two.*plugin-one")));
    QVERIFY(!l_registry.registerAuthenticator(std::make_shared<StubAuthenticator>(QStringLiteral("oauth2")), QStringLiteral("plugin-two")));

    l_registry.unregisterAll(QStringLiteral("plugin-two"));
    QVERIFY(l_registry.hasSystem(QStringLiteral("oauth2")));
}

void tst_AuthenticatorRegistry::onlyAKnownSystemCanBecomeActive()
{
    AuthenticatorRegistry l_registry;
    l_registry.registerAuthenticator(std::make_shared<StubAuthenticator>(QStringLiteral("password")), QStringLiteral("core"));

    QVERIFY(!l_registry.setActive(QStringLiteral("oauth2")));
    QVERIFY(l_registry.setActive(QStringLiteral("password")));
    QCOMPARE(l_registry.activeId(), QStringLiteral("password"));
}

void tst_AuthenticatorRegistry::unregisterAllRemovesExactlyThatOwner()
{
    AuthenticatorRegistry l_registry;
    l_registry.registerAuthenticator(std::make_shared<StubAuthenticator>(QStringLiteral("password")), QStringLiteral("core"));
    l_registry.registerAuthenticator(std::make_shared<StubAuthenticator>(QStringLiteral("oauth2")), QStringLiteral("plugin-one"));
    l_registry.registerAuthenticator(std::make_shared<StubAuthenticator>(QStringLiteral("saml")), QStringLiteral("plugin-one"));

    l_registry.unregisterAll(QStringLiteral("plugin-one"));

    QVERIFY(!l_registry.hasSystem(QStringLiteral("oauth2")));
    QVERIFY(!l_registry.hasSystem(QStringLiteral("saml")));
    QVERIFY(l_registry.hasSystem(QStringLiteral("password")));
}

void tst_AuthenticatorRegistry::loginWithoutASystemIsUnavailable()
{
    AuthenticatorRegistry l_registry;
    logIn(l_registry);
    QCOMPARE(m_answers.size(), 1);
    QVERIFY(m_answers.first().kind == AuthOutcome::Kind::Unavailable);
}

void tst_AuthenticatorRegistry::pluginBringsItsSystem()
{
    AuthenticatorRegistry l_registry;
    l_registry.registerAuthenticator(std::make_shared<StubAuthenticator>(QStringLiteral("password")), QStringLiteral("core"));
    LoginPluginStarter l_starter(l_registry);
    StubLoginPlugin l_plugin;
    ServerPluginContext l_context(nullptr, loginPluginInfo());
    QVERIFY(l_starter.addPlugin(&l_plugin, l_context));
    QVERIFY(l_registry.setActive(QStringLiteral("oauth2")));
    logIn(l_registry);
    QCOMPARE(m_answers.last().message, QStringLiteral("oauth2"));

    // Without its plugin nobody logs in; the server does not quietly go
    // back to another system.
    QVERIFY(l_starter.removePlugin(QStringLiteral("test.login")).isEmpty());
    logIn(l_registry);
    QVERIFY(m_answers.last().kind == AuthOutcome::Kind::Unavailable);

    // An updated plugin is in use again right away.
    QVERIFY(l_starter.addPlugin(&l_plugin, l_context));
    logIn(l_registry);
    QCOMPARE(m_answers.last().message, QStringLiteral("oauth2"));
}

void tst_AuthenticatorRegistry::openLoginsEndWhenThePluginStops()
{
    AuthenticatorRegistry l_registry;
    std::function<void()> l_late_answer;
    LoginPluginStarter l_starter(l_registry);
    StubLoginPlugin l_plugin;
    l_plugin.later = &l_late_answer;
    ServerPluginContext l_context(nullptr, loginPluginInfo());
    QVERIFY(l_starter.addPlugin(&l_plugin, l_context));
    QVERIFY(l_registry.setActive(QStringLiteral("oauth2")));
    logIn(l_registry);
    QVERIFY(m_answers.isEmpty());

    l_starter.removePlugin(QStringLiteral("test.login"));
    QCOMPARE(m_answers.size(), 1);
    QVERIFY(m_answers.first().kind == AuthOutcome::Kind::Unavailable);

    // An answer that still arrives is too late.
    l_late_answer();
    QCOMPARE(m_answers.size(), 1);
}

}
}

QTEST_GUILESS_MAIN(tests::unittests::tst_AuthenticatorRegistry)

#include "tst_authenticator_registry.moc"
