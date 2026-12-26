#include "core/actions/ic_chat_actions.h"

#include "akashi/log_event.h"
#include "akashi/permissions.h"
#include "core/actions/evidence_actions.h"
#include "core/actions/ooc_chat_actions.h"
#include "core/client_identity.h"
#include "core/client_person.h"
#include "core/player_directory.h"
#include "core/server_message.h"
#include "core/server_settings.h"
#include "core/text_filter_registry.h"
#include "packets/text_utils.h"
#include "protocol/ao2/judge.h"
#include "protocol/ao2/names.h"
#include "protocol/ao2_format.h"
#include "world/area.h"
#include "world/floodguard.h"
#include "world/testimony_recorder.h"

#include <QRegularExpression>

namespace akashi {

static const QString SAY_IC = QStringLiteral("say_ic");
// Part of a message.
static const QString PRESENT_EVIDENCE = QStringLiteral("present_evidence");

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

ao2::IcToClient IcChatActions::Shown::of(const ao2::IcMessage &f_line) const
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

IcChatActions::IcChatActions(Actions &f_actions, const PlayerDirectory &f_players, const TextFilterRegistry &f_filters, const ServerSettings &f_settings, PairGroups &f_pair_groups, Floodguard &f_floodguard) :
    m_actions(f_actions),
    m_players(f_players),
    m_filters(f_filters),
    m_settings(f_settings),
    m_pair_groups(f_pair_groups),
    m_floodguard(f_floodguard)
{
    m_actions.add<IcLine>(SAY_IC, std::bind_front(&IcChatActions::say, this));
    m_actions.add(PRESENT_EVIDENCE);
}

Refusal IcChatActions::maySpeak(const ClientIdentity &f_identity, const QString &f_text, bool f_is_comment) const
{
    if (!f_identity.canPerform(permission::ic_chat)) {
        return "You cannot speak while muted.";
    }
    // Comments come while somebody else speaks, so they have their own pause.
    const bool l_is_time = f_is_comment ? m_pair_groups.isCommentAllowed(f_identity) : f_identity.area()->isMessageAllowed();
    // The client keeps the text when nothing comes back.
    if (!l_is_time || !m_floodguard.isMessageAllowed() || f_identity.character().isEmpty() || !f_identity.canTakePart()) {
        return QString();
    }
    // Nobody says the same twice, but may go on to the next statement twice.
    const bool l_is_command = jumpCommand(Ao2Format::unescape(f_text)).hasMatch() || f_text == ">" || f_text == "<";
    return !f_text.isEmpty() && f_text == f_identity.last_message && !l_is_command ? Refusal(QString()) : std::nullopt;
}

// Both chose each other, and stand at the same place.
const ClientIdentity *IcChatActions::partnerOf(const ClientIdentity &f_identity, const Area &f_area) const
{
    const QList<int> l_ids = f_area.identities();
    for (const int l_id : l_ids) {
        const ClientIdentity *l_other = m_players.identityById(l_id);
        if (l_other && l_other != &f_identity && l_other->char_id == f_identity.pairing_with && l_other->pairing_with == f_identity.char_id && l_other->pos == f_identity.pos) {
            return l_other;
        }
    }
    return nullptr;
}

void IcChatActions::showPartner(const ClientIdentity *f_partner, Shown &f_shown)
{
    f_shown.partner.other_char_id = f_partner ? f_partner->char_id : -1;
    f_shown.partner.other_name = f_partner ? f_partner->iniswap : QStringLiteral("0");
    f_shown.partner.other_emote = f_partner ? f_partner->emote : QStringLiteral("0");
    f_shown.partner.other_offset = f_partner ? f_partner->offset : QStringLiteral("0");
    f_shown.partner.other_flip = f_partner ? f_partner->flipping : QStringLiteral("0");
    f_shown.partner_look = f_partner ? f_partner->look : QString();
}

// For clients that cannot move the picture: the speaker goes to the middle, and
// the partner keeps the distance.
static void moveToMiddle(ao2::IcToClient &f_message)
{
    static const QLatin1Char s_separator('&');
    const auto l_move = [](QString &f_offset, int f_distance) {
        const QString l_y = f_offset.section(s_separator, 1, 1);
        f_offset = QString::number(f_offset.section(s_separator, 0, 0).toInt() - f_distance);
        if (!l_y.isEmpty()) {
            f_offset += s_separator + l_y;
        }
    };
    const int l_distance = f_message.self_offset.section(s_separator, 0, 0).toInt();
    if (f_message.other_char_id >= 0) {
        l_move(f_message.other_offset, l_distance);
    }
    l_move(f_message.self_offset, l_distance);
}

Outcome IcChatActions::say(const Actor &f_actor, int f_area_id, IcLine f_line)
{
    ClientIdentity *l_speaker = m_players.identityById(f_actor.client_identity_id);
    f_line.char_id = f_actor.character_id;
    // A plugin that names no character means the player as they look now.
    if (l_speaker && f_line.char_name.isEmpty()) {
        f_line.char_name = l_speaker->iniswap.isEmpty() ? l_speaker->character() : l_speaker->iniswap;
        f_line.emote = f_line.emote.isEmpty() ? l_speaker->emote : f_line.emote;
        f_line.side = f_line.side.isEmpty() ? l_speaker->pos : f_line.side;
        f_line.showname = f_line.showname.isEmpty() ? l_speaker->showname() : f_line.showname;
        f_line.self_offset = f_line.self_offset.isEmpty() ? l_speaker->offset : f_line.self_offset;
        f_line.look = l_speaker->look;
        f_line.pair_requested = l_speaker->pairing_with;
    }
    if (l_speaker && l_speaker->first_person) {
        f_line.emote.clear();
    }
    // What was really typed, for the log and to notice repetitions.
    const bool l_is_too_long = f_line.message_text.size() > m_settings.maximum_characters();
    const QString l_typed = f_line.message_text.trimmed();
    const QString l_text = stripZalgo(l_typed);
    f_line.message_text = l_text;
    const QString l_char_name = f_line.char_name;
    const Refusal l_untidy = f_line.tidy();
    Actor l_actor = f_actor;
    if (f_line.has_pair_data) {
        l_actor.showname = f_line.showname;
    }

    const std::optional<PairScene> l_scene_before = l_speaker ? m_pair_groups.sceneOf(*l_speaker) : std::nullopt;
    const bool l_is_comment = l_scene_before && l_scene_before->is_comment;

    const auto l_permission = [&](const ClientIdentity &f_identity) -> Refusal {
        if (f_identity.areaId() != f_area_id) {
            return "You can only speak in the area that you are in.";
        }
        if (const Refusal l_refusal = maySpeak(f_identity, l_text, l_is_comment)) {
            return l_refusal;
        }
        if (l_is_comment && l_text.size() > m_settings.pair_comment_length()) {
            return QStringLiteral("A comment can have at most %1 characters.").arg(m_settings.pair_comment_length());
        }
        if (l_untidy || l_is_too_long) {
            return l_untidy.value_or(QString());
        }
        const std::optional<QString> l_filtered = m_filters.apply(f_identity, l_text, TextChannel::Ic);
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
        // A look could tell who is hidden behind another character.
        if (f_line.char_name != l_char_name) {
            f_line.look.clear();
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
        const bool l_has_moved = l_speaker && l_speaker->pos != l_position;
        const auto l_place = [l_speaker] { return l_speaker ? l_speaker->next_offset + l_speaker->next_flipping : QString(); };
        const QString l_place_before = l_place();
        if (l_speaker) {
            l_speaker->last_message = l_text;
            l_speaker->iniswap = f_line.char_name;
            l_speaker->emote = f_line.emote;
            l_speaker->look = f_line.look;
            l_speaker->flipping = QString::number(f_line.flip);
            l_speaker->next_flipping = l_speaker->flipping;
            l_speaker->pos = l_position;
            if (f_line.has_pair_data) {
                l_speaker->setShowname(f_line.showname);
                l_speaker->offset = f_line.self_offset;
                l_speaker->next_offset = l_speaker->offset;
                if (m_pair_groups.isOn()) {
                    const Outcome l_outcome = m_pair_groups.choose(*l_speaker, f_line.pair_requested);
                    if (!l_outcome.text.isEmpty()) {
                        l_shown.tellSpeaker(serverMessage(m_settings, l_outcome.text));
                    }
                }
                else {
                    l_speaker->pairing_with = f_line.pair_requested;
                }
            }
        }

        if (f_line.evidence > 0) {
            const Outcome l_outcome = presentEvidence(l_actor, l_area.id(), f_line.evidence, l_shown.revealed_evidence);
            if (!l_outcome.is_done) {
                // The message goes out without it.
                f_line.evidence = 0;
                l_shown.tellSpeaker(serverMessage(m_settings, l_outcome.text));
            }
        }
        if (l_has_moved) {
            l_shown.tellSpeaker(evidenceList(l_area, *l_speaker));
        }

        if (f_line.has_pair_data) {
            l_shown.scene = l_speaker ? m_pair_groups.sceneOf(*l_speaker, f_line.pair_front_back != QLatin1String("^1")) : std::nullopt;
            if (l_shown.scene) {
                // Some clients cannot read an order, so it is only there when it says something.
                if (!l_shown.scene->is_speaker_in_front) {
                    f_line.pair_front_back = QStringLiteral("^1");
                }
                else if (f_line.pair_front_back == QLatin1String("^1")) {
                    f_line.pair_front_back.clear();
                }
                showPartner(l_shown.scene->partner, l_shown);
            }
            else {
                showPartner(l_speaker && !m_pair_groups.isOn() ? partnerOf(*l_speaker, l_area) : nullptr, l_shown);
            }
        }

        // The testimony has what is said on the main stage. A comment can still
        // go through it.
        if (!l_is_comment || l_area.testimonyRecorder()->state() == TestimonyRecorder::State::Playback) {
            testify(l_area, l_actor, l_speaker, f_line, l_shown);
        }
        if (l_speaker) {
            l_shown.position = l_speaker->pos;
        }
        if (l_shown.revealed_evidence >= 0) {
            l_shown.notices.append({std::nullopt, false});
        }

        if (!l_is_comment) {
            l_area.updateLastIcMessage(l_shown.of(f_line).write().fields());
            l_area.startMessageFloodguard(m_settings.message_floodguard());
        }
        if (l_shown.statement) {
            l_area.setPlayerOnStage(-1);
        }
        else if (!l_is_comment) {
            l_area.setPlayerOnStage(l_speaker ? l_speaker->id() : -1);
        }
        if (l_speaker) {
            f_action.afterwards([this, l_speaker, l_is_comment, l_stands_elsewhere = l_place() != l_place_before] {
                m_pair_groups.hasSpoken(*l_speaker, l_is_comment);
                if (l_stands_elsewhere) {
                    m_pair_groups.showMoved(*l_speaker);
                }
            });
        }
        m_floodguard.start(m_settings.global_message_floodguard());
        f_action.log(log_type::IC, l_text);
        return std::nullopt;
    };

    const auto l_packets = [&](const IcLine &f_seen, const ClientIdentity &f_receiver) {
        QList<Packet> l_list;
        for (const Notice &l_notice : std::as_const(l_shown.notices)) {
            if (!l_notice.only_speaker || f_receiver.id() == l_actor.client_identity_id) {
                l_list.append(l_notice.packet ? *l_notice.packet : evidenceList(*l_spoken_in, f_receiver));
            }
        }
        ao2::IcToClient l_message = l_shown.of(f_seen);
        // Everybody finds the evidence at another place in their own list.
        if (l_shown.revealed_evidence >= 0 && !l_shown.statement) {
            l_message.evidence = l_spoken_in->visibleIndexByEvidenceIndex(l_shown.revealed_evidence, f_receiver.pos, f_receiver.canPerform(permission::area_cm));
        }
        if (l_shown.scene && !l_shown.statement) {
            if (f_receiver.person().wants_pair_groups) {
                l_list.append(l_shown.scene->packet.write());
            }
            else if (l_shown.scene->is_speaker_in_the_middle) {
                moveToMiddle(l_message);
            }
        }
        if (f_receiver.person().wants_message_extras && !l_shown.statement) {
            ao2::MessageExtrasToClient l_extras;
            if (f_seen.char_name == l_char_name) {
                l_extras.look = f_seen.look;
                l_extras.partner_look = l_shown.partner_look;
            }
            // The effects count the characters of the text. Spaces around it
            // are not counted, one in front is from an additive message.
            if (l_message.message_text.trimmed() == l_typed) {
                l_extras.text_effects = f_seen.text_effects;
            }
            if (!l_extras.look.isEmpty() || !l_extras.text_effects.isEmpty() || !l_extras.partner_look.isEmpty()) {
                l_list.append(l_extras.write());
            }
        }
        return l_list << l_message.write();
    };
    return m_actions.run(SAY_IC, l_actor, f_area_id, f_line, l_permission, l_change, l_packets);
}

// Presenting hidden evidence shows it to everybody from then on.
Outcome IcChatActions::presentEvidence(const Actor &f_actor, int f_area_id, int &f_index, int &f_revealed)
{
    PresentedEvidence l_evidence{f_index};
    const auto l_change = [&](Action &f_action) -> Refusal {
        Area &l_area = f_action.area();
        if (!isBetween(l_evidence.index, 1, static_cast<int>(l_area.evidence().size()))) {
            return "There is no such evidence.";
        }
        f_index = l_evidence.index;
        const ClientIdentity *l_speaker = m_players.identityById(f_actor.client_identity_id);
        if (l_speaker && l_area.evidenceAccess() == EvidenceStore::Access::HiddenCm) {
            f_revealed = l_area.evidenceIndexByVisibleIndex(f_index, l_speaker->pos, l_speaker->canPerform(permission::area_cm));
            if (f_revealed >= 0) {
                l_area.setEvidenceOwnerToAll(f_revealed);
            }
        }
        return std::nullopt;
    };
    return m_actions.run(PRESENT_EVIDENCE, f_actor, f_area_id, l_evidence, noPermissionNeeded, l_change, nobodyIsTold);
}

void IcChatActions::move(const Area &f_area, ClientIdentity *f_speaker, const QString &f_position, Shown &f_shown) const
{
    const QString l_position = sanitizePosition(f_position);
    if (f_speaker && f_speaker->pos != l_position) {
        f_speaker->pos = l_position;
        f_shown.tellSpeaker(evidenceList(f_area, *f_speaker));
    }
}

void IcChatActions::testify(Area &f_area, const Actor &f_actor, ClientIdentity *f_speaker, const IcLine &f_line, Shown &f_shown) const
{
    using State = TestimonyRecorder::State;
    TestimonyRecorder &l_recorder = *f_area.testimonyRecorder();
    const State l_state = l_recorder.state();
    if (l_state == State::Stopped || (l_state != State::Playback && l_state != State::Update && f_line.message_text.isEmpty())) {
        return;
    }
    if (l_state == State::Playback) {
        replay(f_area, f_actor, f_speaker, f_line.message_text, f_shown);
        return;
    }

    if (l_state != State::Update && l_recorder.statementIndex() == -1) {
        f_shown.is_title = true;
        f_shown.text_color = 3;
        f_shown.tellArea(ao2::SplashToClient{.splash = QStringLiteral("testimony1"), .variant = QStringLiteral("0")}.write());
    }
    if (f_line.message_text.contains('>') || f_line.message_text.contains('<')) {
        f_shown.tellSpeaker(serverMessage(m_settings, "Unable to add statements containing '>' or '<'."));
        return;
    }

    Statement l_statement(f_shown.of(f_line).write().fields());
    l_statement.setTextColor(l_state == State::Recording && f_shown.is_title ? "3" : "1");
    if (l_state == State::Recording) {
        if (l_recorder.statementIndex() < m_settings.maximum_statements()) {
            l_recorder.record(l_statement);
        }
        else {
            f_shown.tellSpeaker(serverMessage(m_settings, "Unable to add more statements. The maximum amount of statements has been reached."));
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
        f_shown.tellSpeaker(serverMessage(m_settings, "Unable to update an empty statement. Please use /add."));
    }
    else {
        l_recorder.replace(l_index, l_statement);
        f_shown.text_color = 1;
        f_shown.tellSpeaker(serverMessage(m_settings, "Updated current statement."));
    }
}

void IcChatActions::replay(Area &f_area, const Actor &f_actor, ClientIdentity *f_speaker, const QString &f_text, Shown &f_shown) const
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
        f_shown.tellSpeaker(serverMessage(m_settings, "There is no testimony to play back."));
        return;
    }
    const auto &[l_statement, l_playback] = *l_jump;
    f_shown.tellArea(serverMessage(m_settings, (f_actor.ooc_name.isEmpty() ? f_actor.displayName() : f_actor.ooc_name) + " " + l_what));
    if (l_playback == Playback::Looped) {
        f_shown.tellArea(serverMessage(m_settings, "Last statement reached. Looping to first statement."));
    }
    else if (l_playback == Playback::StayedAtFirst && f_text != ">" && f_text != "=") {
        f_shown.tellSpeaker(serverMessage(m_settings, "First statement reached."));
    }
    // It belongs to nobody, or the client of the one who said it would think
    // that its own message came back.
    f_shown.statement = ao2::IcToClient::read(Packet(ao2::HEADER_MS, l_statement.playbackFields()));
    move(f_area, f_speaker, l_statement.side(), f_shown);
}

} // namespace akashi

#include "ic_chat_actions.moc"
