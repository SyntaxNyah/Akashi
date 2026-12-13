#pragma once

#include "akashi_core_export.h"
#include "core/actions.h"

#include <QObject>
#include <QString>

class ServerSettings;

namespace akashi {

class PlayerDirectory;
class World;

namespace ooc {
Q_NAMESPACE
// Where a message goes. Plugins see these names with a small first letter.
enum class Channel
{
    Area,
    Cm,              // /a, as a CM to an area they own
    OwnedAreas,      // /s, to all of them
    Global,          // /g
    Advert,          // /need
    Pm,              // /pm, only to the player in "to"
    Moderators,      // /m
    GlobalModerator, // /gm, the same people but with the area
    AreaModerator,   // /lm, as a moderator to the area
};
Q_ENUM_NS(Channel)
} // namespace ooc

struct AKASHI_CORE_EXPORT OocMessage
{
    Q_GADGET
    Q_PROPERTY(QString message MEMBER message)
    Q_PROPERTY(akashi::ooc::Channel channel MEMBER channel)
    Q_PROPERTY(QString name MEMBER name)
    Q_PROPERTY(int to MEMBER to)

  public:
    QString message;
    ooc::Channel channel = ooc::Channel::Area;
    QString name = {}; // who says it, without things like [G]; empty takes it from the one who acts
    int to = -1;       // the player a private message is for
};

// What the server itself says out of character.
Packet serverMessage(const ServerSettings &f_settings, const QString &f_text);

// Everything that people say out of character.
class AKASHI_CORE_EXPORT OocChatActions
{
  public:
    OocChatActions(Actions &f_actions, const World &f_world, const PlayerDirectory &f_players, const ServerSettings &f_settings);

    // Whether somebody may use a channel like global chat is up to the caller.
    // A mute and the areas a CM owns are checked here.
    Outcome say(const Actor &f_actor, int f_area_id, OocMessage f_message);

  private:
    Refusal mayTalk(const ClientIdentity &f_identity, int f_area_id, ooc::Channel f_channel) const;
    ActionReceivers receivers(const Actor &f_actor, const OocMessage &f_message) const;
    QList<Packet> packets(const Actor &f_actor, const QString &f_area, const OocMessage &f_seen, const ClientIdentity &f_receiver) const;

    Actions &m_actions;
    const World &m_world;
    const PlayerDirectory &m_players;
    const ServerSettings &m_settings;
};

} // namespace akashi
