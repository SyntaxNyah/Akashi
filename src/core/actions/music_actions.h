#pragma once

#include "core/actions.h"

#include <QObject>

namespace akashi {

// Where a song came from.
namespace music {
Q_NAMESPACE_EXPORT(AKASHI_CORE_EXPORT)
enum class Source
{
    List,       // picked from the music list
    Play,       // typed after /play or /play_ambience
    Background, // belongs to the background that was just set
    Jukebox,
    Plugin,
};
Q_ENUM_NS(Source)
} // namespace music

struct AKASHI_CORE_EXPORT Song
{
    Q_GADGET
    Q_PROPERTY(QString song MEMBER song)
    Q_PROPERTY(akashi::music::Source source MEMBER source)
    Q_PROPERTY(QString title MEMBER title)
    Q_PROPERTY(int effects MEMBER effects)
    Q_PROPERTY(bool loops MEMBER loops)
    Q_PROPERTY(QString showname MEMBER showname)

  public:
    QString song; // the file or address
    music::Source source = music::Source::Plugin;
    QString title = {}; // what /currentmusic shows instead of the file
    int effects = -1;   // how the song fades in, -1 when nobody said
    bool loops = true;
    QString showname = {}; // who plays it; empty takes it from the one who acts
};

// The second sound of an area, which runs below the music.
struct AKASHI_CORE_EXPORT Sound
{
    Q_GADGET
    Q_PROPERTY(QString song MEMBER song)
    Q_PROPERTY(akashi::music::Source source MEMBER source)
    Q_PROPERTY(QString showname MEMBER showname)

  public:
    QString song;
    music::Source source = music::Source::Plugin;
    QString showname = {};
};

// What somebody asks the jukebox for.
struct AKASHI_CORE_EXPORT SongRequest
{
    Q_GADGET
    Q_PROPERTY(QString song MEMBER song)
    Q_PROPERTY(akashi::music::Source source MEMBER source)

  public:
    QString song;
    music::Source source = music::Source::Plugin;
};

// Everything that changes what an area hears.
class AKASHI_CORE_EXPORT MusicActions
{
  public:
    MusicActions(Actions &f_actions, const World &f_world);

    Outcome play(const Actor &f_actor, int f_area_id, Song f_song);
    Outcome playAmbience(const Actor &f_actor, int f_area_id, Sound f_sound);
    // Asks the jukebox, which answers and plays the song when its turn comes.
    Outcome request(const Actor &f_actor, int f_area_id, SongRequest f_wish);

  private:
    bool isApproved(const QString &f_song, music::Source f_source) const;

    Actions &m_actions;
    const World &m_world;
};

} // namespace akashi
