#pragma once

// MS, the in-character message. It grew over the years: the first fifteen
// values are always there, the others come in groups, and a group is only
// complete or missing.

#include "protocol/export.h"
#include "protocol/packet.h"

#include <QString>
#include <QStringList>

#include <optional>

namespace ao2 {

// What a message carries in both directions.
struct PROTOCOL_EXPORT IcMessage
{
    QString desk_mod;
    QString preanim;
    QString char_name;
    QString emote;
    QString message_text;
    QString side;
    QString sfx_name;
    int emote_mod = 0;
    int char_id = -1;
    int sfx_delay = 0;
    QString objection_mod; // a number, or "4&name" for a custom shout
    int evidence = 0;
    int flip = 0;
    int realization = 0;
    int text_color = 0;

    // The group with the showname and the partner.
    bool has_pair_data = false;
    QString showname;
    QString pair_front_back; // "^0" or "^1", who stands in front
    QString self_offset;
    int immediate = 0;

    // The group with the effects.
    bool has_effect_data = false;
    int sfx_looping = 0;
    int screenshake = 0;
    QString frames_shake;
    QString frames_realization;
    QString frames_sfx;
    int additive = 0;
    QString effect;

    bool has_blips = false;
    QString blips;

    bool has_slide = false;
    QString slide;
};

// MS: the client says something.
struct PROTOCOL_EXPORT IcToServer : IcMessage
{
    int pair_requested = -1; // the character it wants to stand next to

    static std::optional<IcToServer> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// MS: someone says something. The server adds the partner.
struct PROTOCOL_EXPORT IcToClient : IcMessage
{
    int other_char_id = -1;
    QString other_name;
    QString other_emote;
    QString other_offset;
    QString other_flip;

    static std::optional<IcToClient> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// MEX: how the character and the text of the next MS look. Only the clients know
// what is in the values. With both empty the client asks to get them too.
struct PROTOCOL_EXPORT MessageExtrasToServer
{
    QString look;
    QString text_effects;

    bool isRequest() const { return look.isEmpty() && text_effects.isEmpty(); }

    static std::optional<MessageExtrasToServer> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

// MEX: the same for the MS that follows, with the look of the partner.
struct PROTOCOL_EXPORT MessageExtrasToClient
{
    QString look;
    QString text_effects;
    QString partner_look;

    static std::optional<MessageExtrasToClient> read(const akashi::Packet &f_packet);
    akashi::Packet write() const;
};

} // namespace ao2
