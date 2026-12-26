#pragma once

#include "akashi_core_export.h"
#include "core/actions.h"
#include "protocol/ao2/pair_groups.h"

#include <QDeadlineTimer>
#include <QHash>
#include <QList>
#include <QObject>

#include <memory>
#include <optional>
#include <vector>

class ServerSettings;

namespace akashi {

class ClientIdentity;
class PlayerDirectory;

// How a message of somebody in a group is shown.
struct PairScene
{
    // For clients that know groups.
    ao2::PairSceneToClient packet;
    // For all others, who see an ordinary pair. Null when they see one character.
    const ClientIdentity *partner = nullptr;
    bool is_speaker_in_front = true;
    // They cannot move the picture to the speaker, so the characters move.
    bool is_speaker_in_the_middle = false;
    // It is said from the corner, next to what the focused player says.
    bool is_comment = false;
};

// Players who appear together. Somebody invites the others and is the admin,
// who says how the group is shown. A pair of AO2 is such a group too: old
// clients name the character of their partner, which invites that player.
//
// Nobody is in two groups, or in one of another area.
class AKASHI_CORE_EXPORT PairGroups : public QObject
{
    Q_OBJECT

  public:
    PairGroups(const PlayerDirectory &f_players, const ServerSettings &f_settings, QObject *parent = nullptr);

    // The text of an outcome is for the one who asked. The others are told here.

    // Starts a group when they are in none.
    Outcome invite(ClientIdentity &f_from, const QList<int> &f_players);
    Outcome accept(ClientIdentity &f_player);
    Outcome decline(ClientIdentity &f_player);
    Outcome leave(ClientIdentity &f_player);
    // An old client names the character that it wants to stand next to, or -1,
    // with every message. Only a new choice does something.
    Outcome choose(ClientIdentity &f_player, int f_character);

    // Names the group of an admin, or the next one of somebody in none. It is
    // only for people to read: two groups can have the same. Empty is no name.
    Outcome rename(ClientIdentity &f_player, const QString &f_name);

    bool isOn() const;

    // Only for the admin.
    Outcome remove(ClientIdentity &f_admin, int f_player);
    Outcome changeLayout(ClientIdentity &f_admin, const QString &f_layout);
    Outcome changeFocus(ClientIdentity &f_admin, int f_player);
    // "front", "back", "up" is one to the front, "down" one to the back.
    Outcome changeOrder(ClientIdentity &f_admin, int f_player, const QString &f_step);

    QString describe(const ClientIdentity &f_player) const;
    // Those that the server has turned on.
    QStringList layouts() const;
    // What the client is told that it can use.
    QStringList features() const;

    // Where the player will stand with their next message. Only the previews of
    // the group show it: the stage stays as it is until then.
    void moveTo(ClientIdentity &f_player, const ao2::PairPlaceToServer &f_place) const;
    // Tells the others in the group after somebody has moved.
    void showMoved(const ClientIdentity &f_player) const;

    // Sends the group again, to a client that just asked for it.
    void show(ClientIdentity &f_player) const;

    // Nothing for somebody who is in no group with others. Of two, the speaker
    // says who stands in front.
    std::optional<PairScene> sceneOf(const ClientIdentity &f_speaker, bool f_is_in_front = true) const;
    bool isCommentAllowed(const ClientIdentity &f_speaker) const;
    // Remembers who spoke last. A comment starts the pause until the next one.
    void hasSpoken(const ClientIdentity &f_speaker, bool f_is_comment);

  private:
    struct Group
    {
        QString name;
        QString layout;
        int admin = -1;
        int focus = -1;
        QList<int> members;      // from front to back
        QList<int> joined;       // the first one is there the longest
        QList<int> spoke;        // the last one first
        QHash<int, int> invited; // to the number of the invitation
        QDeadlineTimer next_comment;
    };

    Group *groupOf(int f_player) const;
    Group *groupThatInvited(int f_player) const;
    // Says why not, when they are no admin.
    Group *groupOfAdmin(const ClientIdentity &f_player, QString &f_problem) const;
    // The layout may have been turned off since it was picked.
    QString layoutOf(const Group &f_group) const;
    QString names(const QList<int> &f_players) const;

    ClientIdentity *playerAs(int f_character, const ClientIdentity &f_near) const;
    void watch(const ClientIdentity &f_player);
    void hasMoved(int f_player);
    void endInvitation(int f_player, int f_number);
    void takeOut(Group &f_group, int f_player, const QString &f_reason);
    void endIfAlone(Group &f_group);
    void tell(const Group &f_group, const QString &f_text) const;
    void showAll(const Group &f_group) const;
    // The others can comment before the focused member has said anything.
    void giveStageToFocus(const Group &f_group) const;

    const PlayerDirectory &m_players;
    const ServerSettings &m_settings;
    std::vector<std::unique_ptr<Group>> m_groups;
    int m_last_invitation = 0;
};

} // namespace akashi
