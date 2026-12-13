#include "hello_world_plugin.h"

bool HelloWorldPlugin::start(akashi::PluginContext &f_context)
{
    akashi::CommandSpec l_spec;
    l_spec.name = QStringLiteral("hello");
    l_spec.permissions = {QStringLiteral("none")};
    l_spec.description = QStringLiteral("Says hello from the plugin system.");
    l_spec.arguments = {akashi::Argument::rest("name").defaultsTo("you")};

    return f_context.addCommand(l_spec, &HelloWorldPlugin::cmdHello);
}

void HelloWorldPlugin::cmdHello(akashi::CommandContext &f_context)
{
    f_context.reply("Hello from the plugin system, " + f_context.text("name") + "!");
}
