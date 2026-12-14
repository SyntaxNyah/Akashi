#pragma once

#include "akashi_core_export.h"
#include "connection/connection.h"
#include "core/client_person.h"
#include "core/server_parts.h"
#include "packets/packet_context.h"
#include "protocol/ao2_format.h"

#include <QList>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVariantMap>

#include <optional>

namespace akashi {

class ClientIdentity;
struct Outcome;
struct AuthOutcome;
struct PacketSpec;

// One connection: what comes in over it, the packet limit, and the wait for
// somebody who lost it. Whom it belongs to is in ClientPerson, and what they
// play is in their ClientIdentity. Packet handlers use this through
// PacketContext.
class AKASHI_CORE_EXPORT ClientSession : public QObject, public PacketContext
{
    Q_OBJECT

  public:
    // Takes ownership of the connection. The session outlives any one socket:
    // its signals are the stable surface the server connects to, so a
    // reconnect can bind a fresh connection to the same session.
    ClientSession(const ServerParts &f_parts, Connection *f_connection, int f_id, QObject *parent = nullptr);

    // Runs leave() as a safety net; the server normally calls it explicitly.
    ~ClientSession() override;

    ClientPerson &person() { return m_person; }
    const ClientPerson &person() const { return m_person; }
    // The one that the packet being handled is about, and otherwise the first.
    ClientIdentity &identity() const { return *m_person.active_identity; }

    // Adopts a new connection for this session, replacing and deleting the
    // old one. It gets the packets that had to wait.
    void setConnection(Connection *f_connection);

    // Keeps the session alive after its connection was lost: the characters
    // stay visible and packets wait for them, until either a new
    // connection comes (the person came back) or the timer runs out and
    // reconnectTimedOut() tells the server to delete the session.
    void waitForReconnect(int f_grace_seconds);

    // Stops waiting, either because the person is back or because the server
    // needs the place. setConnection calls this when a new one comes.
    void cancelReconnectWait();

    bool isWaitingForReconnect() const { return m_is_waiting; }

    // Adds an identity. PlayerDirectory has the numbers and has to know it.
    ClientIdentity *addIdentity(int f_id);

    bool isJoined() const override;
    bool isAuthenticated() const override;
    int sessionId() const override;
    int playerId() const override;
    QString character() const override;

    void sendServerMessage(const QString &message) override;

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
    ServerParts m_parts;
    ClientPerson m_person;
    Connection *m_connection = nullptr;

    bool m_is_waiting = false;
    QTimer *m_reconnect_timer;
    QTimer *m_afk_timer;

    // The packet limit counts every second anew.
    qint64 m_packet_second = 0;
    int m_packet_count = 0;

    QString m_character_password;

    int areaId() const;

    // Tells the player why something was not done, or the answer.
    void tellOutcome(const Outcome &f_outcome);
    void tellEvidenceOutcome(const Outcome &f_outcome);

    // After a login or a punishment, which changes what they can use.
    void checkCommandLists();

    // Set once leave() has run, making it idempotent.
    bool m_left = false;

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
