#include "core/actions/music_actions.h"

#include "akashi/area_rule.h"
#include "akashi/log_event.h"
#include "akashi/permissions.h"
#include "core/client_identity.h"
#include "protocol/ao2/music.h"
#include "world/area.h"
#include "world/floor.h"
#include "world/jukebox.h"
#include "world/world.h"

namespace akashi {

// These are functions because the names of the events are not there yet when
// the variables of a file are set up.
static const ActionKind &playMusicKind()
{
    static const ActionKind s_kind{.name = QStringLiteral("play_music"), .rule = AreaEvents::MusicChanged};
    return s_kind;
}
static const ActionKind &playAmbienceKind()
{
    static const ActionKind s_kind{.name = QStringLiteral("play_ambience"), .rule = AreaEvents::AmbienceChanged};
    return s_kind;
}
// Others are only told when the song plays.
static const ActionKind &requestSongKind()
{
    static const ActionKind s_kind{.name = QStringLiteral("request_song"), .rule = AreaEvents::MusicChanged, .only_asks = true};
    return s_kind;
}

static Refusal mayChangeMusic(const ClientIdentity &f_identity)
{
    if (!f_identity.canTakePart()) {
        return "Spectators are blocked from changing the music.";
    }
    return f_identity.canPerform(permission::change_music) ? std::nullopt : Refusal("You are blocked from changing the music.");
}

static Refusal mayChangeAmbience(const ClientIdentity &f_identity)
{
    if (!f_identity.canTakePart()) {
        return "Spectators are blocked from changing the ambience.";
    }
    return f_identity.canPerform(permission::change_music) ? std::nullopt : Refusal("You are blocked from changing the ambience.");
}

MusicActions::MusicActions(Actions &f_actions, const World &f_world) :
    m_actions(f_actions),
    m_world(f_world)
{
    m_actions.add<Song>(playMusicKind(), std::bind_front(&MusicActions::play, this));
    m_actions.add<Sound>(playAmbienceKind(), std::bind_front(&MusicActions::playAmbience, this));
    m_actions.add<SongRequest>(requestSongKind(), std::bind_front(&MusicActions::request, this));
}

// A name in the music list was put there by the owner. What a player types
// after a command may only lead to approved servers.
bool MusicActions::isApproved(const QString &f_song, music::Source f_source) const
{
    return f_source != music::Source::Play || !f_song.contains(QLatin1Char('/')) ||
           Jukebox::validateSong(f_song, m_world.defaultFloor().approved_cdns);
}

Outcome MusicActions::play(const Actor &f_actor, int f_area_id, Song f_song)
{
    if (f_song.showname.isEmpty()) {
        f_song.showname = f_actor.showname;
    }
    const auto l_change = [&](Action &f_action) -> Refusal {
        if (f_song.song.isEmpty()) {
            return "No song was named.";
        }
        if (!isApproved(f_song.song, f_song.source)) {
            return "The song you tried to play is not from an approved CDN.";
        }
        f_action.area().changeMusic(f_song.showname.isEmpty() ? f_actor.character : f_song.showname, f_song.title.isEmpty() ? f_song.song : f_song.title);
        f_action.log(log_type::Music, f_song.song);
        return std::nullopt;
    };
    const auto l_packets = [&](const Song &f_seen, const ClientIdentity &) -> QList<Packet> {
        ao2::MusicToClient l_music{.song = f_seen.song, .character = f_actor.character_id, .showname = f_seen.showname, .loops = f_seen.loops, .channel = 0};
        if (f_seen.effects >= 0) {
            l_music.effects = f_seen.effects;
        }
        return {l_music.write()};
    };
    return m_actions.run(playMusicKind(), f_actor, f_area_id, f_song, mayChangeMusic, l_change, l_packets);
}

Outcome MusicActions::playAmbience(const Actor &f_actor, int f_area_id, Sound f_sound)
{
    if (f_sound.showname.isEmpty()) {
        f_sound.showname = f_actor.showname;
    }
    const auto l_change = [&](Action &f_action) -> Refusal {
        if (!isApproved(f_sound.song, f_sound.source)) {
            return "The song you tried to play is not from an approved CDN.";
        }
        f_action.area().changeAmbience(f_sound.song);
        return std::nullopt;
    };
    const auto l_packets = [&](const Sound &f_seen, const ClientIdentity &) -> QList<Packet> {
        return {ao2::MusicToClient{.song = f_seen.song, .showname = f_seen.showname, .loops = true, .channel = 1}.write()};
    };
    // Whoever may change the background gets the sound that belongs to it.
    const bool l_is_free = f_sound.source == music::Source::Background;
    return m_actions.run(playAmbienceKind(), f_actor, f_area_id, f_sound, l_is_free ? noPermissionNeeded : mayChangeAmbience, l_change, l_packets);
}

Outcome MusicActions::request(const Actor &f_actor, int f_area_id, SongRequest f_wish)
{
    const auto l_change = [&](Action &f_action) -> Refusal {
        f_action.answer(f_action.area().jukebox()->queueSong(f_actor.client_identity_id, f_wish.song));
        return std::nullopt;
    };
    return m_actions.run(requestSongKind(), f_actor, f_area_id, f_wish, mayChangeMusic, l_change, nobodyIsTold);
}

} // namespace akashi
