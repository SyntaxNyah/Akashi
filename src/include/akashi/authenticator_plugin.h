#pragma once

#include "akashi/authenticator.h"
#include "akashi/sdk_version.h"
#include "akashi/server_plugin_context.h"

#include <QObject>
#include <QtPlugin>

#include <memory>

namespace akashi {

// A plugin that provides a way to log in. The server's AuthenticatorRegistry
// asks it for the Authenticator and is the only one holding it.
class AuthenticatorPlugin
{
  public:
    virtual ~AuthenticatorPlugin() = default;

    // The context stays valid as long as the Authenticator lives. Null means
    // the plugin cannot run.
    virtual std::unique_ptr<Authenticator> createAuthenticator(ServerPluginContext &f_context) = 0;
};

} // namespace akashi

#define AkashiAuthenticatorPlugin_iid "org.akashi.AuthenticatorPlugin/" AKASHI_SDK_VERSION
Q_DECLARE_INTERFACE(akashi::AuthenticatorPlugin, AkashiAuthenticatorPlugin_iid)
