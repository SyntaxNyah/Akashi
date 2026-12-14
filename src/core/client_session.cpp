#include "core/client_session.h"

#include "akashi/authenticator.h"
#include "akashi/event.h"
#include "akashi/log_event.h"
#include "akashi/logging_categories.h"
#include "akashi/permissions.h"
#include "core/actions/character_actions.h"
#include "core/actions/evidence_actions.h"
#include "core/actions/ic_chat_actions.h"
#include "core/actions/judge_actions.h"
#include "core/actions/movement_actions.h"
#include "core/actions/music_actions.h"
#include "core/actions/ooc_chat_actions.h"
#include "core/area_rules.h"
#include "core/arup_broadcaster.h"
#include "core/auth_throttle.h"
#include "core/authenticator_registry.h"
#include "core/broadcaster.h"
#include "core/character_list.h"
#include "core/client_identity.h"
#include "core/client_versions.h"
#include "core/command_list_sender.h"
#include "core/command_service.h"
#include "core/log_service.h"
#include "core/moderation_service.h"
#include "core/player_directory.h"
#include "core/player_list.h"
#include "core/server_database.h"
#include "core/server_message.h"
#include "core/server_settings.h"
#include "core/text_filter_registry.h"
#include "log/text_log_writer.h"
#include "packets/packet_service.h"
#include "protocol/ao2/chat.h"
#include "protocol/ao2/evidence.h"
#include "protocol/ao2/handshake.h"
#include "protocol/ao2/moderation.h"
#include "protocol/ao2/music.h"
#include "protocol/ao2/names.h"
#include "protocol/ao2/players.h"
#include "protocol/packet.h"
#include "world/area.h"
#include "world/jukebox.h"
#include "world/rule_registry.h"
#include "world/world.h"

#include <QDateTime>
#include <QPointer>

#include <algorithm>
#include <functional>

namespace akashi {

// How long a connection may sit unidentified before it is dropped. A stock
// client identifies within its first second; anything silent this long is a
// dead or hostile connection taking up a place.
static const int IDENTIFICATION_TIMEOUT_MS = 60000;

ClientSession::ClientSession(const ServerParts &f_parts, akashi::Connection *f_connection, int f_id, QObject *parent) :
    QObject(parent),
    m_parts(f_parts),
    m_person(f_id, f_parts.packets ? &f_parts.packets->outboundInterceptors() : nullptr),
    m_reconnect_timer(new QTimer(this)),
    m_afk_timer(new QTimer(this))
{
    m_person.active_identity = addIdentity(f_id);
    connect(&m_person, &ClientPerson::permissionsChanged, this, &ClientSession::checkCommandLists);
    setConnection(f_connection);

    m_afk_timer->setSingleShot(true);
    connect(m_afk_timer, &QTimer::timeout, this, &ClientSession::onAfkTimeout);

    m_reconnect_timer->setSingleShot(true);
    connect(m_reconnect_timer, &QTimer::timeout, this, &ClientSession::reconnectTimedOut);

    // The session handles the packets its own connection forwards.
    connect(this, &ClientSession::packetReceived, this, &ClientSession::handlePacket);

    QTimer::singleShot(IDENTIFICATION_TIMEOUT_MS, this, [this] {
        if (!m_person.isIdentified()) {
            m_connection->close();
        }
    });
}

ClientSession::~ClientSession() { leave(); }

void ClientSession::waitForReconnect(int f_grace_seconds)
{
    m_is_waiting = true;
    m_reconnect_timer->start(f_grace_seconds * 1000);
}

void ClientSession::cancelReconnectWait()
{
    m_is_waiting = false;
    m_reconnect_timer->stop();
}

ClientIdentity *ClientSession::addIdentity(int f_id)
{
    m_person.identities.append(new ClientIdentity(f_id, m_person, {m_parts.world, m_parts.characters, m_parts.permissions, m_parts.authenticators, m_parts.settings}));
    return m_person.identities.last();
}

// What the client asks for is meant for the active identity.
void ClientSession::changeArea(int f_area_id) { tellOutcome(m_parts.movement_actions->changeArea(identity().actor(), {f_area_id})); }
QStringList ClientSession::floorAreaNames() const { return m_parts.world->areaNamesAround(areaId()); }
std::optional<QString> ClientSession::checkBeforeRule(const QString &f_event, const QVariantMap &f_payload) { return m_parts.area_rules->check(identity(), f_event, f_payload); }
void ClientSession::runAfterRule(const QString &f_event, const QVariantMap &f_payload) { m_parts.area_rules->tell(identity(), f_event, f_payload); }
std::optional<QString> ClientSession::applyTextFilters(const QString &f_text, TextChannel f_channel) const { return m_parts.text_filters->apply(identity(), f_text, f_channel); }
bool ClientSession::canPerform(const QString &f_permission) const { return identity().canPerform(f_permission); }
int ClientSession::characterId() const { return identity().char_id; }

void ClientSession::setConnection(Connection *f_connection)
{
    if (m_connection) {
        disconnect(m_connection, nullptr, this, nullptr);
        m_connection->deleteLater();
    }
    cancelReconnectWait();

    m_connection = f_connection;
    m_connection->setParent(this);
    m_person.address = m_connection->peerAddress();

    connect(m_connection, &Connection::textReceived, this, &ClientSession::handleText);
    connect(m_connection, &Connection::closed, this, &ClientSession::connectionClosed);

    if (!m_person.outbox.setConnection(m_connection) && m_parts.settings) {
        sendServerMessage("Some messages sent while your connection was down were lost.");
    }
}

void ClientSession::leave()
{
    if (m_left) {
        return;
    }
    m_left = true;
#ifdef NET_DEBUG
    qCDebug(akashiNet) << m_person.address.toString() << "disconnected";
#endif
    // A client that never joined has no presence to withdraw - and a rejected
    // (banned) connection must not broadcast ARUPs to the whole server.
    if (m_person.isJoined() && m_parts.world) {
        for (ClientIdentity *l_identity : std::as_const(m_person.identities)) {
            m_parts.movement_actions->leave(*l_identity);
        }
    }
}

void ClientSession::handleText(const QString &f_text)
{
    const QList<Packet> l_packets = m_format.read(f_text);
    for (const Packet &l_packet : l_packets) {
        // One of the packets before may have ended the connection.
        if (!m_connection->isOpen()) {
            return;
        }
        Q_EMIT packetReceived(l_packet);
    }
}

void ClientSession::handlePacket(const akashi::Packet &packet)
{
#ifdef NET_DEBUG
    qCDebug(akashiNet) << "Received packet:" << packet.header() << ":" << packet.fields() << "args length:" << packet.fieldCount();
#endif

    // A session without a server (a test harness) forwards packets through
    // its signal but does not process the game.
    if (!m_parts.packets) {
        return;
    }

    qint64 current_tick = QDateTime::currentSecsSinceEpoch();
    if (m_packet_second < current_tick) {
        m_packet_second = current_tick;
        m_packet_count = 0;
    }

    ++m_packet_count;
    int hard_limit = m_parts.settings->packet_rate_limit_hard();
    int soft_limit = m_parts.settings->packet_rate_limit_soft();

    if (hard_limit > 0 && m_packet_count >= hard_limit) {
        m_person.write(ao2::DisconnectToClient{.reason = "You have been disconnected for sending messages too quickly."}.write());
        m_connection->close();
        return;
    }
    else if (soft_limit > 0 && m_packet_count >= soft_limit) {
        sendServerMessage("You are sending messages too quickly. Please slow down.");
    }

    // Unreadable data still counts against the rate limit above.
    if (packet.isNull()) {
        return;
    }

    if (packet.contentSize() > 16384) {
        return;
    }

    // A header nobody registered is dropped.
    const auto l_spec = m_parts.packets->handlers().spec(packet.header());
    if (!l_spec) {
        return;
    }
    if (packet.player() != akashi::Packet::NO_PLAYER) {
        const auto l_player = std::find_if(m_person.identities.cbegin(), m_person.identities.cend(), [&packet](const ClientIdentity *f_identity) { return f_identity->id() == packet.player(); });
        // It may have left while the packet was on its way.
        if (l_player == m_person.identities.cend()) {
            return;
        }
        m_person.active_identity = *l_player;
    }
    handleRegisteredPacket(packet, *l_spec);
    m_person.active_identity = m_person.identities.first();
}

void ClientSession::handleRegisteredPacket(const akashi::Packet &f_packet, const akashi::PacketSpec &f_spec)
{
    if (!canPerform(f_spec.required_permission)) {
        return;
    }

    resetAfk(f_packet.header());

    m_parts.packets->handlers().handler(f_packet.header())->handle(f_packet, *this);
}

void ClientSession::resetAfk(const QString &f_header)
{
    if (f_header != "CH" && m_person.isJoined()) {
        if (m_person.isAfk()) {
            sendServerMessage("You are no longer AFK.");
            m_person.setAfk(false);
        }
        m_afk_timer->start(m_parts.settings->afk_timeout() * 1000);
    }
}

int ClientSession::floorCount() const
{
    return m_parts.world->floorCount();
}

int ClientSession::floorAreaId(int f_floor_id, int f_x) const
{
    const akashi::Floor *l_floor = m_parts.world->floorById(f_floor_id);
    if (!l_floor || f_x < 0 || f_x >= l_floor->area_ids.size())
        return -1;
    return l_floor->area_ids[f_x];
}

int ClientSession::floorAreaToGlobal(int f_local_index) const
{
    const akashi::Floor *l_floor = m_parts.world->floorById(m_parts.world->floorIdForArea(areaId()));
    if (!l_floor || f_local_index < 0 || f_local_index >= l_floor->area_ids.size())
        return -1;
    return l_floor->area_ids[f_local_index];
}

void ClientSession::sendPacket(const akashi::Packet &packet)
{
    identity().sendPacket(packet);
}

void ClientSession::sendServerMessage(const QString &message)
{
    sendPacket(ao2::ChatToClient{.name = m_parts.settings->nickname(), .message = message, .from_server = true}.write());
}

bool ClientSession::isJoined() const { return m_person.isJoined(); }
bool ClientSession::isAuthenticated() const { return m_person.isAuthenticated(); }
int ClientSession::sessionId() const { return m_person.sessionId(); }
int ClientSession::playerId() const { return identity().id(); }
int ClientSession::areaId() const { return identity().areaId(); }
QString ClientSession::character() const { return identity().character(); }

void ClientSession::onAfkTimeout()
{
    if (!m_person.isAfk()) {
        sendServerMessage("You are now AFK.");
        m_person.setAfk(true);
    }
}

void ClientSession::closeConnection() { m_connection->close(); }
QString ClientSession::hwid() const { return m_person.hwid; }
bool ClientSession::isIdentified() const { return m_person.isIdentified(); }

void ClientSession::setHwid(const QString &f_hwid)
{
    m_person.hwid = f_hwid;
    // Whoever comes back needs neither the old connection nor its character.
    Q_EMIT identityKnown();
    // A sanction stored against this hardware id only becomes findable
    // now; the IPID pass at connect ran before the client announced it.
    if (m_parts.moderation) {
        m_parts.moderation->applyStoredSanctions(m_person);
    }
}

std::optional<QString> ClientSession::refuseClient(const QString &f_software, const QString &f_version) const
{
    // The setting is checked when it is read, so it always makes sense.
    QString l_error;
    return akashi::refuseClient(readClientVersions(m_parts.settings->client_versions(), l_error).value_or(QList<ClientVersionRule>()), f_software, f_version);
}

void ClientSession::identify(const QString &f_software, const QString &f_version)
{
    // Clients can write anything here, and moderators get to see it.
    static const int s_longest = 24;
    m_person.software = f_software.simplified().left(s_longest) + QLatin1Char(' ') + f_version.simplified().left(s_longest);
    m_person.advanceStage(ClientPerson::Stage::Identified);
}

void ClientSession::markJoined()
{
    m_person.advanceStage(ClientPerson::Stage::Joined);
}

void ClientSession::finishJoin()
{
    if (m_person.active_identity == m_person.identities.first()) {
        Q_EMIT joined();
    }
    identity().area()->enter(-1, identity().id());
    m_parts.player_list->addIdentity(m_person.active_identity);
}

bool ClientSession::addPlayer()
{
    const auto l_refuse = [this](const QString &f_reason) {
        sendPacket(ao2::AddPlayerToClient{.refusal = f_reason}.write());
        return false;
    };
    // Counts like another connection from the same address.
    if (m_parts.players->sameIpCount(m_person.address) >= m_parts.settings->multiclient_limit() && !m_person.address.isLoopback()) {
        return l_refuse("You already have as many players here as this server allows.");
    }
    const int l_id = m_parts.players->takeId();
    if (l_id < 0) {
        return l_refuse("The server is full.");
    }

    // The answer still goes to the one that asked.
    ClientIdentity *l_asking = m_person.active_identity;
    m_person.active_identity = addIdentity(l_id);
    m_parts.players->addIdentity(m_person.active_identity);
    l_asking->sendPacket(ao2::AddPlayerToClient{.player_id = l_id}.write());
    return true;
}

void ClientSession::removePlayer()
{
    ClientIdentity *l_leaving = m_person.active_identity;
    if (l_leaving == m_person.identities.first()) {
        return;
    }
    m_parts.movement_actions->leave(*l_leaving);
    m_parts.player_list->removeIdentity(l_leaving);
    m_parts.players->removeIdentity(l_leaving);
    m_person.identities.removeOne(l_leaving);
    m_person.active_identity = m_person.identities.first();
    l_leaving->deleteLater();
}

void ClientSession::logConnectionAttempt()
{
    m_parts.log->log({.type = log_type::Connect,
                      .ipid = m_person.ipid,
                      .target_ipid = m_person.address.toString(),
                      .hwid = m_person.hwid});
}

std::optional<akashi::BanRecord> ClientSession::hardwareBan() const
{
    const std::optional<BanInfo> l_ban = m_parts.database->bans.activeByHwid(m_person.hwid);
    if (!l_ban) {
        return std::nullopt;
    }

    akashi::BanRecord l_record;
    l_record.id = l_ban->id;
    l_record.reason = l_ban->reason;
    l_record.permanent = l_ban->isPermanent();
    if (!l_record.permanent) {
        l_record.end = l_ban->until();
    }
    return l_record;
}

QString ClientSession::serverNickname() const { return m_parts.settings->nickname(); }
int ClientSession::maxMessageLength() const { return m_parts.settings->maximum_characters(); }
int ClientSession::maxPlayerCount() const { return m_parts.settings->max_players(); }
QString ClientSession::serverDescription() const { return m_parts.settings->server_description(); }
QUrl ClientSession::assetUrl() const { return m_parts.settings->assetUrl(); }
QString ClientSession::motd() const { return m_parts.settings->motd(); }

int ClientSession::playerCount() const
{
    return m_parts.players->joinedCount();
}

QStringList ClientSession::characters() const
{
    return m_parts.characters->names();
}

QStringList ClientSession::musicList() const
{
    return m_parts.world->defaultFloor().music_ordered;
}

akashi::TimerSnapshot ClientSession::globalTimer() const
{
    return akashi::TimerSnapshot{m_parts.world->timer().isRunning(), int(m_parts.world->timer().remaining())};
}

void ClientSession::announceCharsTaken()
{
    m_parts.broadcaster->takenCharacters(*m_parts.world->areaById(areaId()));
}

void ClientSession::broadcastPlayerCount()
{
    m_parts.area_updates->broadcastNow(akashi::ArupBroadcaster::Type::PlayerCount);
}

bool ClientSession::selectCharacter(int f_char_id)
{
    // A rule says why not. When somebody else has the character, the client
    // just stays in its character list.
    tellOutcome(m_parts.character_actions->change(identity().actor(), areaId(), {f_char_id}));
    return identity().char_id == f_char_id;
}

bool ClientSession::canUseOocChat() const
{
    return canPerform(permission::ooc_chat);
}

QString ClientSession::oocName() const { return identity().oocName(); }
void ClientSession::setOocName(const QString &f_name) { identity().setOocName(f_name); }
bool ClientSession::isInLoginPrompt() const { return m_person.is_in_login_prompt; }

void ClientSession::runCommand(const QString &f_command, const QStringList &f_arguments)
{
    m_parts.log->log({.type = log_type::CMD,
                      .area = m_parts.world->areaById(areaId())->name(),
                      .char_name = character() + " " + identity().showname(),
                      .ooc_name = oocName(),
                      .ipid = m_person.ipid,
                      .message = f_command,
                      .args = m_parts.commands->withoutSecrets(f_command, f_arguments).join(QStringLiteral(" "))});

    m_parts.command_service->runFor(identity(), f_command, f_arguments);
}

void ClientSession::sendCommandList()
{
    m_parts.command_lists->sendTo(identity());
}

void ClientSession::checkCommandLists()
{
    if (m_parts.command_lists) {
        for (ClientIdentity *l_identity : std::as_const(m_person.identities)) {
            m_parts.command_lists->checkPlayer(l_identity);
        }
    }
}

void ClientSession::sayOoc(const QString &f_message)
{
    tellOutcome(m_parts.ooc_chat_actions->say(identity().actor(), areaId(), {.message = f_message}));
}

void ClientSession::sayIc(const ao2::IcToServer &f_message)
{
    tellOutcome(m_parts.ic_chat_actions->say(identity().actor(), areaId(), IcLine(f_message)));
}

void ClientSession::tellOutcome(const Outcome &f_outcome)
{
    if (!f_outcome.text.isEmpty()) {
        sendServerMessage(f_outcome.text);
    }
}

void ClientSession::tellEvidenceOutcome(const Outcome &f_outcome)
{
    tellOutcome(f_outcome);
    // The client may have an old list, or show the change already.
    if (!f_outcome.is_done) {
        sendPacket(evidenceList(*identity().area(), identity()));
    }
}

void ClientSession::addEvidence(const ao2::Evidence &f_evidence)
{
    tellOutcome(m_parts.evidence_actions->add(identity().actor(), areaId(), {f_evidence.name, f_evidence.description, f_evidence.image}));
}

void ClientSession::editEvidence(int f_index, const ao2::Evidence &f_evidence)
{
    tellEvidenceOutcome(m_parts.evidence_actions->edit(identity().actor(), areaId(), {f_index + 1, f_evidence.name, f_evidence.description, f_evidence.image}));
}

void ClientSession::removeEvidence(int f_index)
{
    tellEvidenceOutcome(m_parts.evidence_actions->remove(identity().actor(), areaId(), {f_index + 1}));
}

void ClientSession::setCasingPreferences(const QList<bool> &f_preferences) { m_person.casing_preferences = f_preferences; }

bool ClientSession::hasSong(const QString &f_name) const
{
    return m_parts.world->areaById(areaId())->jukebox()->hasSong(f_name);
}

void ClientSession::pickSong(const QString &f_entry, int f_effects)
{
    const akashi::Area *l_area = m_parts.world->areaById(areaId());
    // A category on the list has no file extension; picking one stops the music.
    const QString l_song = f_entry.contains(QLatin1Char('.')) ? f_entry : ao2::STOP_MUSIC;
    if (l_area->isJukeboxEnabled()) {
        sendServerMessage(m_parts.music_actions->request(identity().actor(), areaId(), {l_song, music::Source::List}).text);
        return;
    }
    // A name on the list may stand for another file.
    const auto l_info = l_area->jukebox()->songInfo(l_song);
    const Song l_play{.song = l_info ? l_info->real_name : l_song, .source = music::Source::List, .effects = f_effects};
    tellOutcome(m_parts.music_actions->play(identity().actor(), areaId(), l_play));
}

void ClientSession::showSplash(const QString &f_splash, const QString &f_variant)
{
    tellOutcome(m_parts.judge_actions->showSplash(identity().actor(), areaId(), {f_splash, f_variant}));
}

void ClientSession::changePenalty(int f_bar, int f_value)
{
    tellOutcome(m_parts.judge_actions->changePenalty(identity().actor(), areaId(), {f_bar, f_value}));
}

void ClientSession::broadcastCaseAlert(const QList<bool> &f_needs, const akashi::Packet &f_packet)
{
    const QSet<bool> l_needs_set(f_needs.begin(), f_needs.end());
    const QList<ClientPerson *> l_clients = m_parts.players->clients();
    for (ClientPerson *l_client : l_clients) {
        const QList<bool> l_preferences = l_client->casing_preferences;
        QSet<bool> l_matches(l_preferences.begin(), l_preferences.end());
        l_matches.intersect(l_needs_set);
        if (!l_matches.isEmpty()) {
            l_client->write(f_packet);
        }
    }
}

void ClientSession::setCharacterPassword(const QString &f_password) { m_character_password = f_password; }

QString ClientSession::areaName() const
{
    return m_parts.world->areaById(areaId())->name();
}

std::optional<QString> ClientSession::playerName(int f_identity_id) const
{
    const ClientIdentity *l_identity = m_parts.players->identityById(f_identity_id);
    return l_identity ? std::optional(l_identity->oocName()) : std::nullopt;
}

void ClientSession::broadcastModerators(const akashi::Packet &f_packet)
{
    const QList<ClientPerson *> l_clients = m_parts.players->clients();
    for (ClientPerson *l_client : l_clients) {
        if (l_client->active_identity->canPerform(permission::receive_modcalls)) {
            l_client->write(f_packet);
        }
    }
}

void ClientSession::recordModcall(const QString &f_reason)
{
    const QString l_area_name = m_parts.world->areaById(areaId())->name();
    m_parts.log->log({.type = log_type::Modcall,
                      .area = l_area_name,
                      .char_name = character() + " " + identity().showname(),
                      .ooc_name = oocName(),
                      .ipid = m_person.ipid,
                      .client_id = QString::number(sessionId()),
                      .message = f_reason});
    if (m_parts.settings->loggingMode() == QStringLiteral("modcall")) {
        m_parts.text_log->writeReport(QStringLiteral("modcall"), l_area_name, m_parts.log->recent(l_area_name));
    }

    const akashi::ModcallEvent l_event{
        .client_session_id = sessionId(),
        .client_identity_id = identity().id(),
        .area_id = areaId(),
        .area_name = l_area_name,
        .char_name = character(),
        .ooc_name = oocName(),
        .ipid = m_person.ipid,
        .reason = f_reason};
    m_parts.rules->publish(akashi::ModcallEvent::id, akashi::eventToMap(l_event), m_parts.services, identity().id(), sessionId());
}

// The MA packet's kick door: resolves the target and phrases the reply;
// the act itself is the server's kick verb.
void ClientSession::kickPlayer(int f_identity_id, const QString &f_reason)
{
    ClientPerson *l_target = m_parts.players->clientById(f_identity_id);
    if (l_target == nullptr) {
        return;
    }
    QString l_moderator_name = "Moderator";
    if (m_parts.settings->authType() == AuthType::ADVANCED) {
        l_moderator_name = m_person.moderator_name;
    }

    const int l_kicked = m_parts.moderation->kick(l_target->ipid, f_reason, l_moderator_name);
    sendServerMessage("Kicked " + QString::number(l_kicked) + " client(s) with ipid " + l_target->ipid + " for reason: " + f_reason);
}

// The MA packet's ban door: minutes become seconds and the KB carries the
// bare reason; the act itself is the server's ban verb.
void ClientSession::banPlayer(int f_identity_id, int f_duration, const QString &f_reason)
{
    ClientPerson *l_target = m_parts.players->clientById(f_identity_id);
    if (l_target == nullptr) {
        return;
    }
    QString l_moderator_name = "Moderator";
    if (m_parts.settings->authType() == AuthType::ADVANCED) {
        l_moderator_name = m_person.moderator_name;
    }

    const long long l_duration_secs = f_duration == -1 ? -2 : static_cast<long long>(f_duration) * 60;
    QString l_error;
    const auto l_person = m_parts.moderation->findPerson(QString::number(f_identity_id), l_error);
    if (!l_person) {
        sendServerMessage(l_error);
        return;
    }
    const auto l_result = m_parts.moderation->banPlayers(*l_person, l_duration_secs, f_reason, l_moderator_name, QStringLiteral("permanently"));
    if (!l_result.saved) {
        sendServerMessage("The ban could not be saved, so they can come back. The server log says why.");
        return;
    }
    sendServerMessage("Banned " + QString::number(l_result.clients_kicked) + " client(s) with ipid " + l_target->ipid + " for reason: " + f_reason + " (ban " + QString::number(l_result.ban_id) + ")");
}

// The prompt speaks only the two core dialects; /login refuses to open it
// for anything else. The synchronous refusals (wrong modpass, unknown
// user) answer before the exit line, the deferred hash outcome after it -
// exactly the bytes the prompt has always sent.
void ClientSession::attemptLogin(const QString &f_message)
{
    const QString l_system_id = m_parts.authenticators->activeId();
    if (l_system_id == QStringLiteral("username")) {
        const QStringList l_login = f_message.split(" ");
        if (l_login.size() < 2) {
            sendServerMessage("You must specify a username and a password");
            sendServerMessage("Exiting login prompt.");
            m_person.is_in_login_prompt = false;
            return;
        }
        authenticate({l_login[0], l_login[1]});
    }
    else {
        authenticate({f_message});
    }
    sendServerMessage("Exiting login prompt.");
    m_person.is_in_login_prompt = false;
}

void ClientSession::authenticate(const QStringList &f_args)
{
    if (m_person.isAuthenticated()) {
        sendServerMessage("You are already logged in!");
        return;
    }

    akashi::AuthThrottle *l_throttle = m_parts.auth_throttle;
    if (l_throttle->isLockedOut(m_person.ipid)) {
        sendServerMessage("Too many failed login attempts. Try again in " + QString::number(l_throttle->remainingLockoutSeconds(m_person.ipid)) + " seconds.");
        return;
    }

    const akashi::AuthRequest l_request{sessionId(), m_person.ipid, f_args};
    m_parts.authenticators->authenticate(l_request, [l_session = QPointer<ClientSession>(this)](const AuthOutcome &f_outcome) {
        // The answer can take a while, and they may be gone by then.
        if (l_session) {
            l_session->onAuthOutcome(f_outcome);
        }
    });
}

void ClientSession::onAuthOutcome(const akashi::AuthOutcome &f_outcome)
{
    // The login is the same for all players of the connection.
    akashi::AuthThrottle *l_throttle = m_parts.auth_throttle;
    switch (f_outcome.kind) {
    case akashi::AuthOutcome::Kind::Granted:
        m_person.moderator_name = f_outcome.moderator_name;
        m_person.setAclRoleId(f_outcome.acl_role_id);
        m_person.setAuthenticated(true);
        m_person.write(ao2::LoginToClient{.result = QStringLiteral("1")}.write());
        if (!f_outcome.message.isEmpty())
            m_person.write(serverMessage(*m_parts.settings, f_outcome.message));
        l_throttle->recordSuccess(m_person.ipid);
        break;
    case akashi::AuthOutcome::Kind::Refused:
        m_person.write(ao2::LoginToClient{.result = QStringLiteral("0")}.write());
        if (!f_outcome.message.isEmpty())
            m_person.write(serverMessage(*m_parts.settings, f_outcome.message));
        l_throttle->recordFailure(m_person.ipid);
        break;
    case akashi::AuthOutcome::Kind::Challenge:
        // The hook for multi-round systems; the fields relay verbatim,
        // with no throttle record and no log - nothing was decided yet.
        m_person.write(ao2::LoginToClient{.result = QStringLiteral("challenge"), .values = f_outcome.challenge}.write());
        return;
    case akashi::AuthOutcome::Kind::Unavailable:
        // Nobody decided anything, so this is no failed attempt.
        m_person.write(ao2::LoginToClient{.result = QStringLiteral("0")}.write());
        m_person.write(serverMessage(*m_parts.settings, f_outcome.message));
        return;
    }

    // The login log falls back to "Moderator" when the system names
    // nobody, which is how the simple system has always logged.
    m_parts.log->log({.type = log_type::Login,
                      .area = m_parts.world->areaById(areaId())->name(),
                      .char_name = character() + " " + identity().showname(),
                      .ooc_name = oocName(),
                      .ipid = m_person.ipid,
                      .moderator = f_outcome.moderator_name.isEmpty() ? QStringLiteral("Moderator") : f_outcome.moderator_name,
                      .success = m_person.isAuthenticated()});
}

QString ClientSession::activeAuthSystemId() const
{
    return m_parts.authenticators ? m_parts.authenticators->activeId() : QString();
}

} // namespace akashi
