#pragma once

#include "akashi/action.h"
#include "akashi_core_export.h"
#include "connection/connection.h"
#include "core/command_service.h"
#include "core/permission_registry.h"
#include "core/server_parts.h"
#include "packets/packet_context.h"
#include "packets/packet_service.h"
#include "protocol/ao2_format.h"
#include "world/area.h"

#include <QHostAddress>
#include <QList>
#include <QObject>
#include <QQueue>
#include <QSet>
#include <QString>
#include <QTimer>
#include <QVariantMap>

#include <memory>
#include <optional>

namespace akashi {

class ClientIdentity;
class TextFilterRegistry;
struct Outcome;
struct AuthOutcome;
struct PacketSpec;

// One connection and the person behind it: the login, mutes and other
// punishments, what they want to receive, and the packet limit. What they play
// is in their ClientIdentity. Packet handlers use this through PacketContext.
class AKASHI_CORE_EXPORT ClientSession : public QObject, public PacketContext
{
    Q_OBJECT

  public:
    // How far this connection has come: a fresh socket, past the handshake,
    // or a full player in the world. The stage only ever moves forward.
    enum class SessionStage
    {
        Connected,
        Identified,
        Joined,
    };

    // Takes ownership of the connection. The session outlives any one socket:
    // its signals are the stable surface the server connects to, so a
    // reconnect can bind a fresh connection to the same session.
    ClientSession(const ServerParts &f_parts, Connection *f_connection, int f_id, QObject *parent = nullptr);

    // Runs leave() as a safety net; the server normally calls it explicitly.
    ~ClientSession() override;

    // Sends a packet, or holds it while the connection is down so a returning
    // client gets it replayed. All outgoing packets go through here. The packet
    // is for every player of the client; sendPacket() is for the active one.
    void write(const Packet &f_packet);

    // Adopts a new connection for this session, replacing and deleting the
    // old one, and sends whatever was held while no connection was open.
    void setConnection(Connection *f_connection);

    // Keeps the session alive after its connection was lost: the characters
    // stay visible and outgoing packets are held, until either a new
    // connection comes (the person came back) or the timer runs out and
    // reconnectTimedOut() tells the server to delete the session.
    void waitForReconnect(int f_grace_seconds);

    // Stops waiting, either because the person is back or because the server
    // needs the place. setConnection calls this when a new one comes.
    void cancelReconnectWait();

    bool isWaitingForReconnect() const { return waiting_for_reconnect; }

    // Adds an identity. PlayerDirectory has the numbers and has to know it.
    ClientIdentity *addIdentity(int f_id);

    // The first one is there from the start, with the number of the session, and
    // stays to the end.
    QList<ClientIdentity *> identities;

    // The one that the packet being handled is about, and otherwise the first.
    ClientIdentity *active_identity = nullptr;

    Connection *connection = nullptr;

    // Outgoing packets held while the connection is down, sent once a new
    // one binds. Bounded: when full the oldest is dropped, and the person
    // is told about the gap when they reconnect.
    QQueue<Packet> pending_packets;
    bool pending_overflowed = false;
    int id = 0;
    QHostAddress remote_ip;
    QString session_hwid;
    QString session_ipid;
    QString session_full_ipid;

    // The server's packet pipeline.

    // Authentication.
    bool authenticated = false;
    QString acl_role_id;
    QString moderator_name;
    QString password;
    bool logging_in = false;

    // Idle tracking.
    bool afk = false;
    QTimer *afk_timer = nullptr;

    // Set while the session survives a lost connection, bounded by the timer.
    bool waiting_for_reconnect = false;
    QTimer *reconnect_timer = nullptr;

    // Rate limiter.
    qint64 rate_limit_tick = 0;
    int packet_count = 0;

    // Active per-person punishments, keyed by id so plugins can add their
    // own without a new field.
    QSet<QString> sanctions;
    QList<int> charcurse_list;

    bool hasSanction(const QString &f_id) const { return sanctions.contains(f_id); }
    void setSanction(const QString &f_id, bool f_active);

    // Receive-preferences: what this person wants delivered to them.
    bool advert_enabled = true;
    bool pm_muted = false;
    bool global_enabled = true;
    QList<bool> casing_preferences = {false, false, false, false, false};

    // The character id AO uses for "no character": a spectator.
    const int SPECTATOR_ID = -1;

    QString ipid() const;
    // Only for storing and checking. People and plugins get ipid().
    const QString &fullIpid() const { return session_full_ipid; }
    SessionStage stage() const;

    // Moves the lifecycle forward; a lower or equal stage is a no-op.
    void advanceStage(SessionStage f_stage);
    bool isJoined() const override;
    bool isAuthenticated() const override;
    int sessionId() const override;
    int playerId() const override;

    // These are about the active identity.
    QString name() const;
    void setName(const QString &f_name);
    QString character() const override;
    void setCharacter(const QString &f_character);
    QString characterName() const;
    void setCharacterName(const QString &f_showname);
    int areaId() const;
    void setAreaId(const int f_area_id);

    void sendServerMessage(const QString &message) override;

    // The OOC login prompt: a parser over the authenticate verb, keeping
    // the historic prompt dance byte for byte.
    void loginAttempt(QString message);

    // Applies an authentication outcome to this session: the AUTH verdict
    // packet, the messages, the throttle record and the login log.
    void onAuthOutcome(const akashi::AuthOutcome &f_outcome);
    void changeArea(int f_area_id) override;
    int floorCount() const override;
    int floorAreaId(int f_floor_id, int f_x) const override;
    QStringList floorAreaNames() const override;
    int floorAreaToGlobal(int f_local_index) const override;
    std::optional<QString> checkBeforeRule(const QString &f_event, const QVariantMap &f_payload = {}) override;
    void runAfterRule(const QString &f_event, const QVariantMap &f_payload = {}) override;

    // --- The PacketContext surface the packet handlers use ---

    void closeConnection() override;
    QString hwid() const override;
    bool isIdentified() const override;
    void setHwid(const QString &f_hwid) override;
    void identify(const QString &f_software, const QString &f_version) override;
    std::optional<QString> refuseClient(const QString &f_software, const QString &f_version) const override;
    // The program of the client and its version, like "AO2 2.10.0", as it says
    // itself. Empty before the client said it.
    QString software() const { return m_software; }
    void markJoined() override;
    void finishJoin() override;
    bool addPlayer() override;
    void removePlayer() override;
    void logConnectionAttempt() override;
    std::optional<BanRecord> hardwareBan() const override;
    QString serverNickname() const override;
    int maxMessageLength() const override;
    int maxPlayerCount() const override;
    QString serverDescription() const override;
    QUrl assetUrl() const override;
    QString motd() const override;
    int playerCount() const override;
    QStringList characters() const override;
    QStringList musicList() const override;
    TimerSnapshot globalTimer() const override;
    void announceCharsTaken() override;
    void broadcastPlayerCount() override;
    bool selectCharacter(int f_char_id) override;
    bool canUseOocChat() const override;
    QString oocName() const override;
    void setOocName(const QString &f_name) override;
    bool isInLoginPrompt() const override;
    void attemptLogin(const QString &f_message) override;
    QString activeAuthSystemId() const override;
    // The one door every login goes through: the already-authenticated and
    // throttle guards, then the server's single active authenticator. The
    // outcome comes back through onAuthOutcome, and only if this session
    // still exists - ids get reused, so delivery is never id-based.
    void authenticate(const QStringList &f_args) override;
    void runCommand(const QString &f_command, const QStringList &f_arguments) override;
    void sendCommandList() override;
    void sayIc(const ao2::IcToServer &f_message) override;
    void sayOoc(const QString &f_message) override;
    void setCasingPreferences(const QList<bool> &f_preferences) override;
    int characterId() const override;
    std::optional<QString> applyTextFilters(const QString &f_text, akashi::TextChannel f_channel) const override;

    bool isAfk() const;
    // Marks all of their identities, or takes the mark away.
    void setAfk(bool f_afk);
    bool isPmMuted() const;
    void setPmMuted(bool f_pm_muted);
    bool isAdvertEnabled() const;
    void setAdvertEnabled(bool f_advert_enabled);
    bool isCharCursed() const;
    void setCharCursed(bool f_char_cursed);

    QHostAddress remoteIp() const;
    QString moderatorName() const;
    void setModeratorName(const QString &f_name);
    QString aclRoleId() const;
    void setAclRoleId(const QString &f_role_id);
    void setAuthenticated(bool f_state);

    void setInLoginPrompt(bool f_in_login_prompt);
    bool isGlobalEnabled() const;
    void setGlobalEnabled(bool f_global_enabled);
    QList<bool> casingPreferences() const;
    QList<int> charCurseList() const;
    void addCharCurse(int f_char_id);
    void clearCharCurse();
    void closeSocket();
    bool hasSong(const QString &f_name) const override;
    void pickSong(const QString &f_entry, int f_effects) override;

    void addEvidence(const ao2::Evidence &f_evidence) override;
    void editEvidence(int f_index, const ao2::Evidence &f_evidence) override;
    void removeEvidence(int f_index) override;
    void showSplash(const QString &f_splash, const QString &f_variant) override;
    void changePenalty(int f_bar, int f_value) override;

    void broadcastCaseAlert(const QList<bool> &f_needs, const Packet &f_packet) override;
    void setCharacterPassword(const QString &f_password) override;
    bool canPerform(const QString &f_permission) const override;
    QString areaName() const override;
    std::optional<QString> playerName(int f_identity_id) const override;
    void broadcastModerators(const Packet &f_packet) override;
    void recordModcall(const QString &f_reason) override;
    void kickPlayer(int f_identity_id, const QString &f_reason) override;
    void banPlayer(int f_identity_id, int f_duration, const QString &f_reason) override;

  public Q_SLOTS:
    // Handles an incoming packet, checking authorisation and argument count.
    void handlePacket(const akashi::Packet &packet);

    // Withdraws the person's presence from the server: area roster, ARUP
    // counts, invites and CM spots. Idempotent, and runs while the session
    // is alive - never from the destructor doing real work.
    void leave();

    void sendPacket(const akashi::Packet &packet) override;
    void sendPacket(QString header, QStringList contents);
    void sendPacket(QString header);

    void onAfkTimeout();

  Q_SIGNALS:
    // The person completed the join handshake.
    void joined();

    // The hardware id came in, so now it is certain who this is.
    void identityKnown();

    // Every packet that arrives, and the end of the connection.
    void packetReceived(const akashi::Packet &f_packet);
    void connectionClosed(akashi::DisconnectKind f_kind);

    // The reconnect wait ran out with nobody coming back; the server
    // deletes the session on this.
    void reconnectTimedOut();

  private:
    // Where the connection stands in its lifecycle; advanceStage moves it.
    SessionStage m_stage = SessionStage::Connected;
    QString m_software;

    // Tells the player why something was not done, or the answer.
    void tellOutcome(const Outcome &f_outcome);
    void tellEvidenceOutcome(const Outcome &f_outcome);

    // After a login or a punishment, which changes what they can use.
    void checkCommandLists();

    // Set once leave() has run, making it idempotent.
    bool m_left = false;

    ServerParts m_parts;

    // Turns text from the connection into packets. Text that cannot be read
    // becomes a null packet, so it still counts towards the message limit.
    void handleText(const QString &f_text);

    // What this client speaks.
    Ao2Format m_format;

    // Runs a packet through its registered handler after the usual checks.
    void handleRegisteredPacket(const Packet &f_packet, const PacketSpec &f_spec);

    // Marks the person active again; any packet except the keepalive counts.
    void resetAfk(const QString &f_header);
};

} // namespace akashi
