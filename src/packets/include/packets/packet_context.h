#pragma once

// Server internals: this can change with any server build. A plugin that
// includes it lists "internals" in its plugin.json and is rebuilt with every
// server.

#include "akashi/text_filter.h"
#include "akashi_core_export.h"
#include "protocol/packet.h"

#include <QDateTime>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVariantMap>

#include <optional>

namespace ao2 {
struct Evidence;
struct IcToServer;
}

namespace akashi {

// A ban entry as a handler needs it to tell the client.
struct BanRecord
{
    int id = -1;
    QString reason;
    QDateTime end;
    bool permanent = false;
};

// What a timer currently shows, for the TI packets sent on join.
struct TimerSnapshot
{
    bool running = false;
    int remaining_ms = 0;
};

// Everything a packet handler may see and do. The connection implements it,
// so handlers never depend on the server's concrete classes.
class AKASHI_CORE_EXPORT PacketContext
{
  public:
    virtual ~PacketContext() = default;

    // The network.
    virtual void sendPacket(const Packet &f_packet) = 0;
    virtual void sendServerMessage(const QString &f_message) = 0;
    virtual void closeConnection() = 0;

    // Who is connected.
    virtual int sessionId() const = 0;
    // The number of the player that the packet is about.
    virtual int playerId() const = 0;
    virtual QString hwid() const = 0;
    virtual bool isIdentified() const = 0;
    virtual bool isJoined() const = 0;

    // Handshake steps, in the order a client performs them.
    virtual void setHwid(const QString &f_hwid) = 0;
    virtual void identify(const QString &f_software, const QString &f_version) = 0;
    // Why a client with this program may not join, for the player to read.
    // f_software is empty when it did not say. Nothing when it may.
    virtual std::optional<QString> refuseClient(const QString &f_software, const QString &f_version) const = 0;
    virtual void markJoined() = 0;
    // Puts the player into its area and the player list.
    virtual void finishJoin() = 0;

    // Adds one more player to this connection and tells the client its number,
    // or why not. The rest of the packet is about the new player then.
    virtual bool addPlayer() = 0;
    // Takes the player out of the game. Does nothing for the first one.
    virtual void removePlayer() = 0;

    // Admission bookkeeping.
    virtual void logConnectionAttempt() = 0;
    virtual std::optional<BanRecord> hardwareBan() const = 0;

    // World data the handshake hands out.
    virtual int playerCount() const = 0;
    virtual QStringList characters() const = 0;
    virtual QStringList musicList() const = 0;
    virtual TimerSnapshot globalTimer() const = 0;

    // World changes handlers may trigger.
    virtual void announceCharsTaken() = 0;
    virtual void broadcastPlayerCount() = 0;
    virtual bool selectCharacter(int f_char_id) = 0;

    // Out-of-character chat.
    virtual bool canUseOocChat() const = 0;
    virtual QString oocName() const = 0;
    virtual void setOocName(const QString &f_name) = 0;
    virtual bool isInLoginPrompt() const = 0;
    virtual void attemptLogin(const QString &f_message) = 0;

    // Authentication: the single active system's id (the FL token and the
    // AUTH packet's field 0), and the one verb every login door calls.
    virtual QString activeAuthSystemId() const = 0;
    virtual void authenticate(const QStringList &f_args) = 0;
    virtual void runCommand(const QString &f_command, const QStringList &f_arguments) = 0;
    // Sends the commands the player can use, now and whenever they change.
    virtual void sendCommandList() = 0;
    virtual void sayOoc(const QString &f_message) = 0;

    // Evidence. An index counts in the list that this client sees, from 0.
    virtual void addEvidence(const ao2::Evidence &f_evidence) = 0;
    virtual void editEvidence(int f_index, const ao2::Evidence &f_evidence) = 0;
    virtual void removeEvidence(int f_index) = 0;

    // Casing alerts.
    virtual void setCasingPreferences(const QList<bool> &f_preferences) = 0;

    // In-character chat.
    virtual void sayIc(const ao2::IcToServer &f_message) = 0;

    // Who is playing.
    virtual QString character() const = 0;
    virtual int characterId() const = 0;
    // Runs the invoker's active text filters for the given chat surface;
    // no value means the message drops.
    virtual std::optional<QString> applyTextFilters(const QString &f_text, TextChannel f_channel) const = 0;

    // Music.
    virtual bool hasSong(const QString &f_name) const = 0;
    // Plays the entry of the music list, or asks the jukebox for it, and tells
    // the client when that is refused.
    virtual void pickSong(const QString &f_entry, int f_effects) = 0;

    // Judge controls.
    virtual void showSplash(const QString &f_splash, const QString &f_variant) = 0;
    virtual void changePenalty(int f_bar, int f_value) = 0;

    // Areas.
    virtual void changeArea(int f_area_index) = 0;
    virtual int floorCount() const = 0;
    virtual int floorAreaId(int f_floor_id, int f_x) const = 0;

    // The area names visible to this client (only their floor).
    virtual QStringList floorAreaNames() const = 0;
    // Maps a floor-local area index to the global area id.
    virtual int floorAreaToGlobal(int f_local_index) const = 0;

    // General rule dispatch against the client's current area and floor.
    // checkBeforeRule returns the block reason, or nullopt if allowed.
    virtual std::optional<QString> checkBeforeRule(const QString &f_event, const QVariantMap &f_payload = {}) = 0;
    virtual void runAfterRule(const QString &f_event, const QVariantMap &f_payload = {}) = 0;

    // Casing: sends the alert to every client whose preferences match a need.
    virtual void broadcastCaseAlert(const QList<bool> &f_needs, const Packet &f_packet) = 0;

    // The password a client wants to unlock a protected character with.
    virtual void setCharacterPassword(const QString &f_password) = 0;

    // Configuration values proto handlers need.
    virtual QString serverNickname() const = 0;
    virtual int maxMessageLength() const = 0;
    virtual int maxPlayerCount() const = 0;
    virtual QString serverDescription() const = 0;
    virtual QUrl assetUrl() const = 0;
    virtual QString motd() const = 0;
    // Moderation.
    virtual bool isAuthenticated() const = 0;
    virtual bool canPerform(const QString &f_permission) const = 0;
    virtual QString areaName() const = 0;
    // The OOC name of another connected player; empty-but-present names stay.
    virtual std::optional<QString> playerName(int f_identity_id) const = 0;
    virtual void broadcastModerators(const Packet &f_packet) = 0;
    virtual void recordModcall(const QString &f_reason) = 0;
    virtual void kickPlayer(int f_identity_id, const QString &f_reason) = 0;
    virtual void banPlayer(int f_identity_id, int f_duration, const QString &f_reason) = 0;
};

} // namespace akashi
