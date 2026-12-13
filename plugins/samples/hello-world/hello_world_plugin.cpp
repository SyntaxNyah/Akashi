#include "hello_world_plugin.h"

bool HelloWorldPlugin::start(akashi::PluginContext &f_context)
{
    akashi::CommandSpec l_spec;
    l_spec.name = QStringLiteral("hello");
    l_spec.permissions = {QStringLiteral("none")};
    l_spec.usage = QStringLiteral("/hello");
    l_spec.description = QStringLiteral("Says hello from the plugin system.");

    return f_context.addCommand(l_spec, &HelloWorldPlugin::cmdHello);
}

void HelloWorldPlugin::cmdHello(akashi::CommandContext &f_context)
{
    f_context.reply(QStringLiteral("Hello from the plugin system!"));
}
