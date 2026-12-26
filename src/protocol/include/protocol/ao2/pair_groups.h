#pragma once

// Pair groups, which are not from AO2. The server sends these only to clients
// that asked for them with an empty PG. All changes are commands.

#include "protocol/export.h"
#include "protocol/packet.h"

#include <QList>
#include <QString>

#include <optional>

namespace ao2 {

// PGI: somebody invites the player. Without seconds the invitation is over.
struct PROTOCOL_EXPORT PairInvitationToClient
{
    int player = -1;
    QString name;
    QString layout;
    int members = 0;
    int seconds = 0;
    QString group;

    akashi::Packet write() const;
};

// PG: the group that the player is in, or none without members.
struct PROTOCOL_EXPORT PairGroupToClient
{
    struct Member
    {
        int player = -1;
        QString offset; // as in an MS, like "20&-5"
        bool is_flipped = false;
        bool is_invited = false;
    };

    QString layout;
    int admin = -1;
    int focus = -1;
    QString name;
    QList<Member> members; // from front to back

    akashi::Packet write() const;
};

// PGP: where the player stands now, without saying something.
struct PROTOCOL_EXPORT PairPlaceToServer
{
    QString offset; // as in an MS, like "20&-5"
    bool is_flipped = false;

    static std::optional<PairPlaceToServer> read(const akashi::Packet &f_packet);
};

// PGS: the group in which the MS that follows is said. It comes before the MEX.
struct PROTOCOL_EXPORT PairSceneToClient
{
    struct Member
    {
        int player = -1;
        // Empty for the speaker, who is in the MS.
        QString name;
        QString emote;
        QString position;
        QString offset; // as in an MS, like "20&-5"
        bool is_flipped = false;
        QString look;
    };

    QString layout;
    int focus = -1;
    int speaker = -1;
    QList<Member> members; // from front to back

    akashi::Packet write() const;
};

} // namespace ao2
