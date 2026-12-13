#include "play_once_plugin.h"

#include "akashi/command_context.h"
#include "akashi/permissions.h"

bool PlayOncePlugin::start(akashi::ServerPluginContext &f_context)
{
    akashi::CommandSpec l_spec;
    l_spec.name = QStringLiteral("play_once");
    l_spec.permissions = {akashi::permission::music_play};
    l_spec.description = QStringLiteral("Plays a song in the area once, without looping.");
    l_spec.arguments = {akashi::Argument::rest("song")};

    return f_context.addCommand(l_spec, [&f_context](akashi::CommandContext &f_command) {
        // The source "play" makes the same rules count as for /play.
        const QVariantMap l_song{{"song", f_command.text("song")}, {"source", "play"}, {"loops", false}};
        if (const akashi::Refusal l_refusal = f_context.performFor(f_command.identityId(), "play_music", l_song)) {
            f_command.reply(*l_refusal);
        }
    });
}
