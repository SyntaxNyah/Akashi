#include "core/ic_chat.h"

#include "akashi/event.h"
#include "akashi/log_event.h"
#include "akashi/permissions.h"
#include "core/client_session.h"
#include "core/player_directory.h"
#include "core/server_settings.h"
#include "packets/text_utils.h"
#include "protocol/ao2/chat.h"
#include "protocol/ao2/evidence.h"
#include "protocol/ao2/judge.h"
#include "protocol/ao2/names.h"
#include "protocol/ao2_format.h"
#include "world/area.h"
#include "world/floodguard.h"
#include "world/testimony_recorder.h"

#include <QRegularExpression>

namespace akashi {

static const ActionKind &sayKind()
{
    static const ActionKind s_kind{.name = QStringLiteral("say_ic"), .rule = IcMessageEvent::id};
    return s_kind;
}

// Part of a message. The rules for it are their own, so it is an action of its
// own, but plugins find the evidence in say_ic.
static const ActionKind &presentEvidenceKind()
{
    static const ActionKind s_kind{.name = QStringLiteral("present_evidence"), .rule = EvidencePresentedEvent::id};
    return s_kind;
}

struct PresentedEvidence
{
    Q_GADGET
    Q_PROPERTY(int index MEMBER index)

  public:
    int index = 0;
};

// Goes to a statement of the testimony, like >3 or <2.
static QRegularExpressionMatch jumpCommand(const QString &f_text)
{
    static const QRegularExpression s_jump("(?<arrow>>|<)(?<int>\\d+)");
    return s_jump.match(f_text);
}

static bool isBetween(int f_value, int f_lowest, int f_highest) { return f_value >= f_lowest && f_value <= f_highest; }

static Packet evidenceList(const Area &f_area, const ClientSession &f_client)
{
    return ao2::EvidenceListToClient{.evidence = f_area.visibleEvidence(f_client.canPerform(permission::area_cm), f_client.pos())}.write();
}

IcLine::IcLine()
{
    desk_mod = QStringLiteral("1");
    preanim = QStringLiteral("-");
    sfx_name = QStringLiteral("1");
    objection_mod = QStringLiteral("0");
    has_pair_data = true;
}

Refusal IcLine::tidy()
{
    static const QStringList s_desk_mods = {"0", "1", "2", "3", "4", "5"};
    if (desk_mod == "chat") { // from old clients
        desk_mod = "1";
    }
    if (emote_mod == 4) { // would crash clients
        emote_mod = 6;
    }
    if (!s_desk_mods.contains(desk_mod) || !isBetween(emote_mod, 0, 6) || emote_mod == 3 || !isBetween(flip, 0, 1) ||
        !isBetween(realization, 0, 1) || !isBetween(text_color, 0, 11)) {
        return QString();
    }

    // "4&" and the text of a custom shout, or a number.
    static const int s_longest_shout = 256;
    if (objection_mod.startsWith(QStringLiteral("4&"))) {
        objection_mod.truncate(2 + s_longest_shout);
    }
    else {
        bool l_is_number = false;
        const int l_shout = objection_mod.toInt(&l_is_number);
        if (!l_is_number || !isBetween(l_shout, 0, 4)) {
            return QString();
        }
        objection_mod = QString::number(l_shout);
    }

    if (has_pair_data) {
        const QString l_showname = stripZalgo(showname.trimmed());
        if (l_showname.size() > 30) {
            return "Your showname is too long! Please limit it to under 30 characters";
        }
        // One of only spaces stays visible as a single space.
        showname = l_showname.isEmpty() && !showname.isEmpty() ? QStringLiteral(" ") : l_showname;
        if (!isBetween(immediate, 0, 1)) {
            return QString();
        }
    }
    if (has_effect_data && (!isBetween(sfx_looping, 0, 1) || !isBetween(screenshake, 0, 1) || !isBetween(additive, 0, 1))) {
        return QString();
    }
    return std::nullopt;
}

ao2::IcToClient IcChat::Shown::of(const ao2::IcMessage &f_line) const
{
    ao2::IcToClient l_message = partner;
    static_cast<ao2::IcMessage &>(l_message) = f_line;
    if (statement) {
        l_message = *statement;
    }
    else {
        if (partner.other_char_id < 0) {
            l_message.pair_front_back.clear();
        }
        if (is_title) {
            l_message.message_text = "~~-- " + f_line.message_text + " --";
        }
        l_message.text_color = text_color.value_or(f_line.text_color);
    }
    if (!position.isEmpty()) {
        l_message.side = position;
    }
    return l_message;
}

IcChat::IcChat(Actions &f_actions, const PlayerDirectory &f_players, const ServerSettings &f_settings, Floodguard &f_floodguard) :
    m_actions(f_actions),
    m_players(f_players),
    m_settings(f_settings),
    m_floodguard(f_floodguard)
{
    m_actions.add<IcLine>(sayKind(), std::bind_front(&IcChat::say, this));
}

Packet IcChat::serverMessage(const QString &f_text) const
{
    return ao2::ChatToClient{.name = m_settings.nickname(), .message = f_text, .from_server = true}.write();
}

Refusal IcChat::maySpeak(const ClientSession &f_client, const QString &f_text) const
{
    if (!f_client.canUseIcChat()) {
        return "You cannot speak while muted.";
    }
    // The client keeps the text when nothing comes back.
    if (!f_client.isIcMessageAllowed() || f_client.isSpectator() || f_client.character().isEmpty() || !f_client.canActInArea()) {
        return QString();
    }
    // Nobody says the same twice, but may go on to the next statement twice.
    const bool l_is_command = jumpCommand(Ao2Format::unescape(f_text)).hasMatch() || f_text == ">" || f_text == "<";
    return !f_text.isEmpty() && f_text == f_client.lastIcMessage() && !l_is_command ? Refusal(QString()) : std::nullopt;
}

// Both chose each other, and stand at the same place.
const ClientSession *IcChat::partnerOf(const ClientSession &f_client, const Area &f_area) const
{
    const int l_wanted = f_client.pairingWith();
    const QList<int> l_ids = f_area.players();
    for (const int l_id : l_ids) {
        const ClientSession *l_other = m_players.clientById(l_id);
        if (l_other && l_other != &f_client && l_other->characterId() == l_wanted && l_other->pairingWith() == f_client.characterId() && l_other->pos() == f_client.pos()) {
            return l_other;
        }
    }
    return nullptr;
}

Outcome IcChat::say(const Actor &f_actor, int f_area_id, IcLine f_line)
{
    ClientSession *l_client = m_players.clientById(f_actor.client_id);
    PlayerState *l_player = l_client ? l_client->active_player : nullptr;
    f_line.char_id = f_actor.character_id;
    // A plugin that names no character means the player as they look now.
    if (l_player && f_line.char_name.isEmpty()) {
        f_line.char_name = l_player->iniswap.isEmpty() ? l_player->character() : l_player->iniswap;
        f_line.emote = f_line.emote.isEmpty() ? l_player->emote : f_line.emote;
        f_line.side = f_line.side.isEmpty() ? l_player->pos : f_line.side;
        f_line.showname = f_line.showname.isEmpty() ? l_player->showname() : f_line.showname;
        f_line.self_offset = f_line.self_offset.isEmpty() ? l_player->offset : f_line.self_offset;
    }
    if (l_player && l_player->first_person) {
        f_line.emote.clear();
    }
    // What was really typed, for the log and to notice repetitions.
    const bool l_is_too_long = f_line.message_text.size() > m_settings.maximum_characters();
    const QString l_text = stripZalgo(f_line.message_text.trimmed());
    f_line.message_text = l_text;
    const Refusal l_untidy = f_line.tidy();
    Actor l_actor = f_actor;
    if (f_line.has_pair_data) {
        l_actor.showname = f_line.showname;
    }

    const auto l_permission = [&](const ClientSession &f_client) -> Refusal {
        if (f_client.areaId() != f_area_id) {
            return "You can only speak in the area that you are in.";
        }
        if (const Refusal l_refusal = maySpeak(f_client, l_text)) {
            return l_refusal;
        }
        if (l_untidy || l_is_too_long) {
            return l_untidy.value_or(QString());
        }
        const std::optional<QString> l_filtered = f_client.applyTextFilters(l_text, TextChannel::Ic);
        f_line.message_text = l_filtered.value_or(QString());
        return l_filtered ? std::nullopt : Refusal(QString()); // what a filter took is not talked about
    };

    Shown l_shown;
    const Area *l_spoken_in = nullptr;
    const auto l_change = [&](Action &f_action) -> Refusal {
        Area &l_area = f_action.area();
        l_spoken_in = &l_area;
        // Again, because plugins and rules may have changed it.
        if (const Refusal l_refusal = f_line.tidy()) {
            return l_refusal->isEmpty() ? QStringLiteral("The message has a value that it cannot have.") : *l_refusal;
        }
        if (f_line.evidence > l_area.evidence().size()) {
            return "There is no such evidence.";
        }
        if (f_line.has_pair_data && l_area.forceImmediate() && f_line.emote_mod != 0 && f_line.emote_mod != 5) {
            f_line.emote_mod = f_line.emote_mod == 6 ? 5 : 0;
            f_line.immediate = 1;
        }
        if (f_line.has_effect_data) {
            // Only the one who spoke last can go on with their message.
            const QStringList l_last = l_area.lastIcMessage();
            if (l_last.isEmpty() || l_last.value(8).toInt() != f_line.char_id) {
                f_line.additive = 0;
            }
            if (f_line.additive == 1) {
                f_line.message_text.prepend(QLatin1Char(' '));
            }
        }

        const QString l_position = sanitizePosition(f_line.side);
        f_line.side = l_area.side().isEmpty() ? l_position : l_area.side();
        const bool l_has_moved = l_player && l_player->pos != l_position;
        if (l_player) {
            l_player->last_message = l_text;
            l_player->iniswap = f_line.char_name;
            l_player->emote = f_line.emote;
            l_player->flipping = QString::number(f_line.flip);
            l_player->pos = l_position;
            if (f_line.has_pair_data) {
                l_player->setShowname(f_line.showname);
                l_player->offset = f_line.self_offset;
                l_player->pairing_with = f_line.pair_requested;
            }
        }

        if (f_line.evidence > 0) {
            const Outcome l_outcome = presentEvidence(l_actor, l_area.id(), f_line.evidence, l_shown.revealed_evidence);
            if (!l_outcome.is_done) {
                // The message goes out without it.
                f_line.evidence = 0;
                l_shown.tellSpeaker(serverMessage(l_outcome.text));
            }
        }
        if (l_has_moved) {
            l_shown.tellSpeaker(evidenceList(l_area, *l_client));
        }

        if (f_line.has_pair_data) {
            const ClientSession *l_partner = l_client ? partnerOf(*l_client, l_area) : nullptr;
            l_shown.partner.other_char_id = l_partner ? f_line.pair_requested : -1;
            l_shown.partner.other_name = l_partner ? l_partner->iniswap() : QStringLiteral("0");
            l_shown.partner.other_emote = l_partner ? l_partner->emote() : QStringLiteral("0");
            l_shown.partner.other_offset = l_partner ? l_partner->offset() : QStringLiteral("0");
            l_shown.partner.other_flip = l_partner ? l_partner->flipping() : QStringLiteral("0");
        }

        testify(l_area, l_actor, l_player, f_line, l_shown);
        if (l_player) {
            l_shown.position = l_player->pos;
        }
        if (l_shown.revealed_evidence >= 0) {
            l_shown.notices.append({std::nullopt, false});
        }

        l_area.updateLastIcMessage(l_shown.of(f_line).write().fields());
        l_area.startMessageFloodguard(m_settings.message_floodguard());
        m_floodguard.start(m_settings.global_message_floodguard());
        f_action.log(log_type::IC, l_text);
        return std::nullopt;
    };

    const auto l_packets = [&](const IcLine &f_seen, const ClientSession &f_receiver) {
        QList<Packet> l_list;
        for (const Notice &l_notice : std::as_const(l_shown.notices)) {
            if (!l_notice.only_speaker || f_receiver.clientId() == l_actor.client_id) {
                l_list.append(l_notice.packet ? *l_notice.packet : evidenceList(*l_spoken_in, f_receiver));
            }
        }
        ao2::IcToClient l_message = l_shown.of(f_seen);
        // Everybody finds the evidence at another place in their own list.
        if (l_shown.revealed_evidence >= 0 && !l_shown.statement) {
            l_message.evidence = l_spoken_in->visibleIndexByEvidenceIndex(l_shown.revealed_evidence, f_receiver.pos(), f_receiver.canPerform(permission::area_cm));
        }
        return l_list << l_message.write();
    };
    return m_actions.run(sayKind(), l_actor, f_area_id, f_line, l_permission, l_change, l_packets);
}

// Presenting hidden evidence shows it to everybody from then on.
Outcome IcChat::presentEvidence(const Actor &f_actor, int f_area_id, int &f_index, int &f_revealed)
{
    PresentedEvidence l_evidence{f_index};
    const auto l_change = [&](Action &f_action) -> Refusal {
        Area &l_area = f_action.area();
        if (!isBetween(l_evidence.index, 1, static_cast<int>(l_area.evidence().size()))) {
            return "There is no such evidence.";
        }
        f_index = l_evidence.index;
        const ClientSession *l_client = m_players.clientById(f_actor.client_id);
        if (l_client && l_area.evidenceAccess() == EvidenceStore::Access::HiddenCm) {
            f_revealed = l_area.evidenceIndexByVisibleIndex(f_index, l_client->pos(), l_client->canPerform(permission::area_cm));
            if (f_revealed >= 0) {
                l_area.setEvidenceOwnerToAll(f_revealed);
            }
        }
        return std::nullopt;
    };
    return m_actions.run(presentEvidenceKind(), f_actor, f_area_id, l_evidence, noPermissionNeeded, l_change, nobodyIsTold);
}

void IcChat::move(const Area &f_area, PlayerState *f_player, const QString &f_position, Shown &f_shown) const
{
    const QString l_position = sanitizePosition(f_position);
    if (f_player && f_player->pos != l_position) {
        f_player->pos = l_position;
        f_shown.tellSpeaker(evidenceList(f_area, *f_player->session()));
    }
}

void IcChat::testify(Area &f_area, const Actor &f_actor, PlayerState *f_player, const IcLine &f_line, Shown &f_shown) const
{
    using State = TestimonyRecorder::State;
    TestimonyRecorder &l_recorder = *f_area.testimonyRecorder();
    const State l_state = l_recorder.state();
    if (l_state == State::Stopped || (l_state != State::Playback && l_state != State::Update && f_line.message_text.isEmpty())) {
        return;
    }
    if (l_state == State::Playback) {
        replay(f_area, f_actor, f_player, f_line.message_text, f_shown);
        return;
    }

    if (l_state != State::Update && l_recorder.statementIndex() == -1) {
        f_shown.is_title = true;
        f_shown.text_color = 3;
        f_shown.tellArea(ao2::SplashToClient{.splash = QStringLiteral("testimony1"), .variant = QStringLiteral("0")}.write());
    }
    if (f_line.message_text.contains('>') || f_line.message_text.contains('<')) {
        f_shown.tellSpeaker(serverMessage("Unable to add statements containing '>' or '<'."));
        return;
    }

    Statement l_statement(f_shown.of(f_line).write().fields());
    l_statement.setTextColor(l_state == State::Recording && f_shown.is_title ? "3" : "1");
    if (l_state == State::Recording) {
        if (l_recorder.statementIndex() < m_settings.maximum_statements()) {
            l_recorder.record(l_statement);
        }
        else {
            f_shown.tellSpeaker(serverMessage("Unable to add more statements. The maximum amount of statements has been reached."));
        }
        return;
    }

    l_recorder.setState(State::Playback);
    const int l_index = l_recorder.statementIndex();
    if (l_state == State::Add) {
        // Behind the current statement, never in front of the title.
        l_recorder.insert(std::max(l_index, 0) + 1, l_statement);
    }
    else if (l_index <= 0 || !l_recorder.statementAt(l_index)) {
        f_shown.tellSpeaker(serverMessage("Unable to update an empty statement. Please use /add."));
    }
    else {
        l_recorder.replace(l_index, l_statement);
        f_shown.text_color = 1;
        f_shown.tellSpeaker(serverMessage("Updated current statement."));
    }
}

void IcChat::replay(Area &f_area, const Actor &f_actor, PlayerState *f_player, const QString &f_text, Shown &f_shown) const
{
    using Playback = TestimonyRecorder::Playback;
    TestimonyRecorder &l_recorder = *f_area.testimonyRecorder();
    const QRegularExpressionMatch l_match = jumpCommand(f_text);
    int l_index = l_recorder.statementIndex();
    QString l_what;
    if (f_text == ">") {
        ++l_index;
        l_what = "moved to the next statement.";
    }
    else if (f_text == "<") {
        --l_index;
        l_what = "moved to the previous statement.";
    }
    else if (f_text == "=") {
        l_what = "repeated the current statement.";
    }
    else if (l_match.hasMatch()) {
        l_index = l_match.captured("int").toInt();
        l_what = "jumped to statement number " + QString::number(l_index) + ".";
    }
    else {
        return;
    }

    const auto l_jump = l_recorder.jumpTo(l_index);
    if (!l_jump) {
        f_shown.tellSpeaker(serverMessage("There is no testimony to play back."));
        return;
    }
    const auto &[l_statement, l_playback] = *l_jump;
    f_shown.tellArea(serverMessage((f_actor.ooc_name.isEmpty() ? f_actor.displayName() : f_actor.ooc_name) + " " + l_what));
    if (l_playback == Playback::Looped) {
        f_shown.tellArea(serverMessage("Last statement reached. Looping to first statement."));
    }
    else if (l_playback == Playback::StayedAtFirst && f_text != ">" && f_text != "=") {
        f_shown.tellSpeaker(serverMessage("First statement reached."));
    }
    // It belongs to nobody, or the client of the one who said it would think
    // that its own message came back.
    f_shown.statement = ao2::IcToClient::read(Packet(ao2::HEADER_MS, l_statement.playbackFields()));
    move(f_area, f_player, l_statement.side(), f_shown);
}

} // namespace akashi

#include "ic_chat.moc"
