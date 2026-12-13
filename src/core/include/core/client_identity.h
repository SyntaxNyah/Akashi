#pragma once

// Server internals: this can change with any server build. A plugin that
// includes it lists "internals" in its plugin.json and is rebuilt with every
// server.

#include "akashi/action.h"
#include "akashi/text_filter.h"
#include "akashi_core_export.h"
#include "protocol/packet.h"

#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QVariantMap>

#include <optional>

namespace akashi {

class Area;
class ClientSession;
struct Resolution;
struct ServerParts;

// Somebody in the game: one entry in the player list, with a character, an
// area and everything that belongs to playing it. A connection has at least
// one, with the same number as the connection. A client can ask for more with
// AP; AO2 clients do not know that packet and always have one.
//
// What belongs to the person behind it, like the login, mutes and the address,
// is in ClientSession and counts for all of their identities.
class AKASHI_CORE_EXPORT ClientIdentity : public QObject
{
    Q_OBJECT

  public:
    ClientIdentity(int f_id, ClientSession *f_session, const ServerParts &f_parts);

    // The number that players see and type. Areas, CMs and invitations use it.
    int id() const { return m_id; }
    ClientSession *session() const { return m_session; }
    // The parts of the server that it works with.
    const ServerParts &parts() const { return m_parts; }
    // Who this is, for an action.
    Actor actor() const;

    // Says in the packet which player it is about, when the client has several.
    void sendPacket(const Packet &f_packet);
    void sendServerMessage(const QString &f_message);

    // --- What the player list shows. A setter only reports a real change. ---

    QString oocName() const { return m_ooc_name; }
    void setOocName(const QString &f_name);

    QString character() const { return m_character; }
    void setCharacter(const QString &f_character);

    QString showname() const { return m_showname; }
    void setShowname(const QString &f_showname);

    int areaId() const { return m_area_id; }
    void setAreaId(int f_area_id);
    Area *area() const;

    // --- How the character looks ---

    int char_id = -1;
    QString iniswap; // the folder that is shown
    bool spectator = true;

    QString pos;
    QString offset;
    QString flipping;
    QString emote;
    // The last pair request that went out with a message. It ends with a new
    // character or area.
    int pairing_with = -1;
    bool first_person = false;

    // To notice when the same is said twice.
    QString last_message;

    // Everything that actions change. One that fails puts it back.
    struct State
    {
        QPointer<Area> area;
        QString character;
        int char_id = -1;
        bool spectator = true;
        QString showname;
        QString iniswap;
        QString pos;
        QString offset;
        QString flipping;
        QString emote;
        int pairing_with = -1;
        QString last_message;
    };
    State state() const;
    void restore(const State &f_state);

    // --- What it may do ---

    // In the area that it is in.
    bool canPerform(const QString &f_permission) const;
    bool canPerformIn(const QString &f_permission, int f_area_id) const;
    // Why, for /why.
    Resolution explainPermission(const QString &f_permission) const;
    // False for somebody who is not invited to an area that others may only look at.
    bool canActInArea() const;
    // Has a character and may do more here than look on.
    bool canTakePart() const;
    bool canModifyEvidence() const;

    // Five seconds have to pass between two large texts.
    bool isSplashReady() const;
    void startSplashCooldown();

    // --- What the person behind it set or was given ---

    bool isAuthenticated() const;
    bool isGlobalEnabled() const;
    bool isAdvertEnabled() const;
    bool isPmMuted() const;
    // What their punishments make of a text, or nothing when a filter took it.
    std::optional<QString> applyTextFilters(const QString &f_text, TextChannel f_channel) const;

    // --- Area rules ---

    // Why the rules of the area are against it, if they are.
    Refusal checkBeforeRule(const QString &f_event, const QVariantMap &f_values = {}) const;
    void runAfterRule(const QString &f_event, const QVariantMap &f_values = {}) const;

    void changePosition(const QString &f_position);
    void updateEvidenceList();
    // The names of the areas on its floor, and how they are doing.
    QStringList floorAreaNames() const;
    void sendFullArup() const;

  Q_SIGNALS:
    void nameChanged(const QString &f_name);
    void characterChanged(const QString &f_character);
    void shownameChanged(const QString &f_showname);
    void areaIdChanged(int f_area_id);

  private:
    // Other positions show other evidence.
    void setPosition(const QString &f_position);

    int m_id;
    ClientSession *m_session;
    const ServerParts &m_parts; // those of the session
    QString m_ooc_name;
    QString m_character; // the folder in the character list
    QString m_showname;
    int m_area_id = 0;
    qint64 m_last_splash_time = 0;
};

} // namespace akashi
