#pragma once

#include "akashi_core_export.h"
#include "core/outbox.h"
#include "protocol/ao2/ic.h"

#include <QHostAddress>
#include <QList>
#include <QObject>
#include <QSet>
#include <QString>

#include <optional>

namespace akashi {

class ClientIdentity;

// The person behind a connection: where they come from, their login, their
// punishments and what they want to see. It counts for all of their identities.
// ClientSession has it, and everybody else uses it to reach the client.
class AKASHI_CORE_EXPORT ClientPerson : public QObject
{
    Q_OBJECT

  public:
    // How far they have come. It only goes forward.
    enum class Stage
    {
        Connected,
        Identified, // the client said which program it is
        Joined,     // has everything and is in an area
    };

    ClientPerson(int f_session_id, const PacketInterceptors *f_interceptors, QObject *parent = nullptr);

    // The number of the connection, which is also that of the first identity.
    int sessionId() const { return m_session_id; }

    // The packet counts for all of their identities. ClientIdentity has
    // sendPacket() for the others.
    void write(const Packet &f_packet) { outbox.send(f_packet); }
    void closeConnection() { outbox.closeConnection(); }

    Stage stage() const { return m_stage; }
    void advanceStage(Stage f_stage);
    bool isIdentified() const { return m_stage >= Stage::Identified; }
    bool isJoined() const { return m_stage >= Stage::Joined; }

    Outbox outbox;

    // The first one is there from the start and stays to the end.
    QList<ClientIdentity *> identities;
    // The one that the packet being handled is about, and otherwise the first.
    ClientIdentity *active_identity = nullptr;

    // --- Where they come from ---

    QHostAddress address;
    QString ipid;
    // Only for storing and checking. People and plugins get the short one.
    QString full_ipid;
    QString hwid;
    // The client says it once, before it joins.
    void setHwid(const QString &f_hwid);
    // The program and its version, like "AO2 2.10.0", as the client says itself.
    QString software;

    // --- Login ---

    bool isAuthenticated() const { return m_is_authenticated; }
    QString aclRoleId() const { return m_acl_role_id; }
    void setAuthenticated(bool f_is_authenticated);
    void setAclRoleId(const QString &f_role_id);
    QString moderator_name;
    // What they write in OOC is their password.
    bool is_in_login_prompt = false;

    // --- Punishments, also those of plugins ---

    const QSet<QString> &sanctions() const { return m_sanctions; }
    bool hasSanction(const QString &f_id) const { return m_sanctions.contains(f_id); }
    void setSanction(const QString &f_id, bool f_active);

    // The characters that are left to somebody with a character curse.
    QList<int> charcurse_list;
    bool mayPlay(int f_character_id) const;

    // --- What they want to see ---

    bool is_global_enabled = true;
    bool is_advert_enabled = true;
    bool is_pm_muted = false;
    QList<bool> casing_preferences = {false, false, false, false, false};
    // Their client asked for the looks and text effects of messages (MEX).
    bool wants_message_extras = false;
    // Their client asked for pair groups (PG, PGI and PGS).
    bool wants_pair_groups = false;

    // A MEX that came for the next packet, and the player it is from.
    struct NextExtras
    {
        int player_id;
        ao2::MessageExtrasToServer extras;
    };
    std::optional<NextExtras> next_extras;

    // --- Away ---

    bool isAfk() const { return m_is_afk; }
    void setAfk(bool f_is_afk);

  Q_SIGNALS:
    // The hardware id came in, so now it is certain who this is.
    void identityKnown();
    // After a login or a punishment, which change what they may do.
    void permissionsChanged();
    void afkChanged(bool f_is_afk);

  private:
    int m_session_id;
    Stage m_stage = Stage::Connected;
    bool m_is_authenticated = false;
    QString m_acl_role_id;
    QSet<QString> m_sanctions;
    bool m_is_afk = false;
};

} // namespace akashi
