#include "server_commands/music_commands.h"

#include "akashi/command_context.h"
#include "akashi/command_spec.h"
#include "akashi/permissions.h"
#include "core/client_session.h"
#include "core/command_service.h"
#include "core/server_context.h"
#include "server_commands/moderation_commands.h"
#include "world/area.h"
#include "world/jukebox.h"

namespace akashi::commands {

void cmdPlay(CommandContext &f_context)
{
    QString l_song = f_context.arguments().join(" ");
    akashi::ClientSession *l_self = f_context.server()->clientById(f_context.clientId());
    if (l_self->isDjBlocked()) {
        f_context.reply("You are blocked from changing the music.");
        return;
    }
    if (l_song == "sin.mp3") {
        l_self->closeSocket();
        return;
    }
    if (l_song.contains('/') && !akashi::Jukebox::validateSong(l_song, f_context.server()->cdnList())) {
        f_context.reply("The song you tried to play is not from an approved CDN.");
        return;
    }
    // Free play is checked by the check_free_play floor rule.
    if (auto l_refusal = l_self->playMusic(l_song, akashi::MusicSource::PlayCommand, -1, 0)) {
        f_context.reply(*l_refusal);
    }
}

void cmdPlayAmbience(CommandContext &f_context)
{
    akashi::ClientSession *l_self = f_context.server()->clientById(f_context.clientId());
    if (l_self->isDjBlocked()) {
        f_context.reply("You are blocked from changing the ambience.");
        return;
    }
    QString l_song = f_context.arguments().join(" ");
    if (l_song.contains('/') && !akashi::Jukebox::validateSong(l_song, f_context.server()->cdnList())) {
        f_context.reply("The song you tried to play is not from an approved CDN.");
        return;
    }
    // Free play is checked by the check_free_play floor rule.
    if (auto l_refusal = l_self->playAmbience(l_song, akashi::MusicSource::PlayCommand)) {
        f_context.reply(*l_refusal);
    }
}

void cmdCurrentMusic(CommandContext &f_context)
{
    akashi::Area *l_area = f_context.server()->areaById(f_context.areaId());
    if (!l_area->currentMusic().isEmpty() && !l_area->currentMusic().contains("~stop.mp3"))
        f_context.reply("The current song is " + l_area->currentMusic() + " played by " + l_area->musicPlayerBy());
    else
        f_context.reply("There is no music playing.");
}

void cmdBlockDj(CommandContext &f_context)
{
    sanctionTarget(f_context, akashi::sanction::dj_blocked, "That player is already DJ blocked!", "DJ blocked player.", "You were blocked from changing the music by a moderator.");
}

void cmdUnblockDj(CommandContext &f_context)
{
    unsanctionTarget(f_context, akashi::sanction::dj_blocked, "That player is not DJ blocked!", "DJ permissions restored to player.", "A moderator restored your music permissions.");
}

void cmdToggleMusic(CommandContext &f_context)
{
    akashi::Area *l_area = f_context.server()->areaById(f_context.areaId());
    l_area->toggleMusic();
    QString l_state = l_area->isMusicAllowed() ? "allowed." : "disallowed.";
    f_context.reply("Music in this area is now " + l_state);
}

void cmdToggleJukebox(CommandContext &f_context)
{
    akashi::Area *l_area = f_context.server()->areaById(f_context.areaId());
    l_area->toggleJukebox();
    QString l_state = l_area->isJukeboxEnabled() ? "enabled." : "disabled.";
    f_context.replyToArea("The jukebox in this area has been " + l_state);
}

void cmdAddMusic(CommandContext &f_context)
{
    QString l_argv_string = f_context.arguments().join(" ");
    QStringList l_argv = l_argv_string.split(",");

    if (l_argv.size() >= 4) {
        f_context.reply("Too many arguments. Addition of song has failed.");
        return;
    }

    QString l_song_name = l_argv.value(0).trimmed();
    QString l_true_name = l_argv.size() >= 2 ? l_argv.value(1).trimmed() : l_song_name;
    int l_song_duration = 0;
    if (l_argv.size() >= 3) {
        bool ok;
        l_song_duration = l_argv.value(2).trimmed().toInt(&ok);
        if (!ok)
            l_song_duration = 0;
    }

    akashi::Jukebox *l_jukebox = f_context.server()->areaById(f_context.areaId())->jukebox();
    f_context.reply(l_jukebox->addSong({l_song_name, l_true_name, l_song_duration}));
}

void cmdAddMusicCategory(CommandContext &f_context)
{
    akashi::Jukebox *l_jukebox = f_context.server()->areaById(f_context.areaId())->jukebox();
    f_context.reply(l_jukebox->addCategory(f_context.arguments().join(" ")));
}

void cmdRemoveCustomMusic(CommandContext &f_context)
{
    akashi::Jukebox *l_jukebox = f_context.server()->areaById(f_context.areaId())->jukebox();
    bool l_success = l_jukebox->removeSong(f_context.arguments().join(" "));
    QString l_message = l_success ? "succeeded." : "failed.";
    f_context.reply("The removal of the entry has " + l_message);
}

void cmdToggleCustomMusic(CommandContext &f_context)
{
    akashi::Jukebox *l_jukebox = f_context.server()->areaById(f_context.areaId())->jukebox();
    l_jukebox->resetToFloor();
    f_context.reply("Custom music list has been reset to the floor defaults.");
}

void cmdClearCustomMusic(CommandContext &f_context)
{
    f_context.server()->areaById(f_context.areaId())->jukebox()->resetToFloor();
    f_context.reply("Custom songs have been cleared.");
}

void cmdJukeboxSkip(CommandContext &f_context)
{
    QString l_name = f_context.character();
    if (!f_context.characterName().isEmpty()) {
        l_name = f_context.characterName();
    }

    akashi::Area *l_area = f_context.server()->areaById(f_context.areaId());

    if (l_area->isJukeboxEnabled()) {
        if (l_area->jukebox()->skip()) {
            f_context.replyToArea(l_name + " has forced a skip. Playing the next available song.");
            return;
        }
        f_context.reply("Unable to skip song. Jukebox is currently empty.");
        return;
    }
    f_context.reply("Unable to skip song. The jukebox is not running.");
}

void registerMusicCommands(CommandService &f_registry)
{
    f_registry.registerCommand(
        {.name = QStringLiteral("play"), .permissions = {akashi::permission::music_play}, .description = QStringLiteral("Plays a song in the area."), .arguments = {Argument::rest("song")}},
        cmdPlay, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("play_ambience"), .aliases = {QStringLiteral("playambience"), QStringLiteral("playa")}, .permissions = {akashi::permission::music_play_ambience}, .description = QStringLiteral("Plays ambient music in the area."), .arguments = {Argument::rest("song")}},
        cmdPlayAmbience, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("currentmusic"), .permissions = {akashi::permission::music_currentmusic}, .description = QStringLiteral("Shows the currently playing song in the area.")},
        cmdCurrentMusic, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("block_dj"), .aliases = {QStringLiteral("blockdj")}, .permissions = {akashi::permission::sanction_block_dj}, .description = QStringLiteral("Blocks a client from changing music, until a time like 1d12h if one is given."), .arguments = {Argument::of("player", "id"), Argument::of("until", "until").toTheEnd().orNothing()}},
        cmdBlockDj, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("unblock_dj"), .aliases = {QStringLiteral("unblockdj")}, .permissions = {akashi::permission::sanction_block_dj}, .description = QStringLiteral("Restores a client's music permissions."), .arguments = {Argument::of("player", "id")}},
        cmdUnblockDj, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("togglemusic"), .permissions = {akashi::permission::cm_togglemusic}, .description = QStringLiteral("Toggles music playing in the area.")},
        cmdToggleMusic, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("togglejukebox"), .permissions = {akashi::permission::music_jukebox}, .description = QStringLiteral("Toggles the jukebox in the area.")},
        cmdToggleJukebox, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("addmusic"), .permissions = {akashi::permission::cm_addmusic}, .usage = QStringLiteral("/addmusic <name>[, truename][, duration]"), .description = QStringLiteral("Adds a song to the custom music list."), .arguments = {Argument::rest("song")}},
        cmdAddMusic, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("addmusiccategory"), .permissions = {akashi::permission::cm_addmusiccategory}, .description = QStringLiteral("Adds a category to the custom music list."), .arguments = {Argument::rest("name")}},
        cmdAddMusicCategory, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("removecustommusic"), .permissions = {akashi::permission::cm_removecustommusic}, .description = QStringLiteral("Removes a song or category from the custom list."), .arguments = {Argument::rest("name")}},
        cmdRemoveCustomMusic, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("togglecustommusic"), .permissions = {akashi::permission::cm_togglecustommusic}, .description = QStringLiteral("Resets the custom music list to floor defaults.")},
        cmdToggleCustomMusic, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("clearcustommusic"), .permissions = {akashi::permission::cm_clearcustommusic}, .description = QStringLiteral("Clears all custom songs in the area.")},
        cmdClearCustomMusic, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("jukebox_skip"), .aliases = {QStringLiteral("jukeboxskip")}, .permissions = {akashi::permission::cm_jukebox_skip}, .description = QStringLiteral("Skips the current jukebox song.")},
        cmdJukeboxSkip, QStringLiteral("core"));
}

} // namespace akashi::commands
