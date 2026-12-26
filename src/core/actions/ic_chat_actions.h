#pragma once

#include "akashi_core_export.h"
#include "core/actions.h"
#include "core/pair_groups.h"
#include "protocol/ao2/ic.h"

#include <QObject>
#include <QString>

class ServerSettings;

namespace akashi {

class Floodguard;
class PlayerDirectory;
class TextFilterRegistry;

// What somebody says in character. The names of the values are those of the
// action and of the packet.
struct AKASHI_CORE_EXPORT IcLine : public ao2::IcToServer
{
    Q_GADGET
    Q_PROPERTY(QString message MEMBER message_text)
    Q_PROPERTY(QString char_name MEMBER char_name)
    Q_PROPERTY(QString showname MEMBER showname)
    Q_PROPERTY(QString emote MEMBER emote)
    Q_PROPERTY(QString preanim MEMBER preanim)
    Q_PROPERTY(QString side MEMBER side)
    Q_PROPERTY(QString sfx_name MEMBER sfx_name)
    Q_PROPERTY(QString objection_mod MEMBER objection_mod)
    Q_PROPERTY(int evidence MEMBER evidence)
    Q_PROPERTY(int text_color MEMBER text_color)
    Q_PROPERTY(int flip MEMBER flip)
    Q_PROPERTY(int pair MEMBER pair_requested)
    Q_PROPERTY(QString offset MEMBER self_offset)

  public:
    IcLine();
    explicit IcLine(const ao2::IcToServer &f_packet) :
        ao2::IcToServer(f_packet) {}

    // From the MEX in front of the message, if there was one.
    QString look;
    QString text_effects;

    // Brings the values into the form that clients understand, or says that
    // it cannot. The reason is empty for what no real client sends.
    Refusal tidy();
};

// Everything that people say in character, with the testimony and the evidence
// that go with it.
class AKASHI_CORE_EXPORT IcChatActions
{
  public:
    IcChatActions(Actions &f_actions, const PlayerDirectory &f_players, const TextFilterRegistry &f_filters, const ServerSettings &f_settings, PairGroups &f_pair_groups, Floodguard &f_floodguard);

    Outcome say(const Actor &f_actor, int f_area_id, IcLine f_line);

  private:
    // Told before the message. Without a packet it is the evidence list, which
    // is different for everybody.
    struct Notice
    {
        std::optional<Packet> packet;
        bool only_speaker = false;
    };

    // What the clients get to see of a line.
    struct Shown
    {
        // With the partner, if there is one.
        ao2::IcToClient partner;
        QString partner_look;
        // The pair group that the speaker is in.
        std::optional<PairScene> scene;
        // Where the speaker stands. Empty leaves what the message says.
        QString position;
        bool is_title = false;
        std::optional<int> text_color;
        // A statement of the testimony, shown instead of the message.
        std::optional<ao2::IcToClient> statement;
        // The place of the evidence in the list of the area, if it was hidden.
        int revealed_evidence = -1;
        QList<Notice> notices;

        ao2::IcToClient of(const ao2::IcMessage &f_line) const;
        void tellSpeaker(const Packet &f_packet) { notices.append({f_packet, true}); }
        void tellArea(const Packet &f_packet) { notices.append({f_packet, false}); }
    };

    Refusal maySpeak(const ClientIdentity &f_identity, const QString &f_text, bool f_is_comment) const;
    const ClientIdentity *partnerOf(const ClientIdentity &f_identity, const Area &f_area) const;
    // Puts the partner next to the speaker, or nobody.
    static void showPartner(const ClientIdentity *f_partner, Shown &f_shown);
    Outcome presentEvidence(const Actor &f_actor, int f_area_id, int &f_index, int &f_revealed);
    void testify(Area &f_area, const Actor &f_actor, ClientIdentity *f_speaker, const IcLine &f_line, Shown &f_shown) const;
    void replay(Area &f_area, const Actor &f_actor, ClientIdentity *f_speaker, const QString &f_text, Shown &f_shown) const;
    // Moves the speaker, who then sees other evidence.
    void move(const Area &f_area, ClientIdentity *f_speaker, const QString &f_position, Shown &f_shown) const;

    Actions &m_actions;
    const PlayerDirectory &m_players;
    const TextFilterRegistry &m_filters;
    const ServerSettings &m_settings;
    PairGroups &m_pair_groups;
    Floodguard &m_floodguard;
};

} // namespace akashi
