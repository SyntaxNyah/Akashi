#include "core/pair_groups.h"

#include "core/client_identity.h"
#include "core/client_person.h"
#include "core/player_directory.h"
#include "core/server_settings.h"
#include "world/area.h"

#include <QTimer>

#include <algorithm>
#include <utility>

namespace akashi {

static const QString TOGETHER = QStringLiteral("together");
static const QString FOLLOW = QStringLiteral("follow");
static const QString COMMENTARY = QStringLiteral("commentary");
static const QString WIDE = QStringLiteral("wide");

static const QString NO_GROUP = QStringLiteral("You are in no pair group.");
static const QString NO_INVITATION = QStringLiteral("Nobody has invited you to a pair group.");

static QString nameOf(const ClientIdentity &f_player)
{
    const QString l_name = f_player.actor().displayName();
    return QStringLiteral("[%1] %2").arg(QString::number(f_player.id()), l_name.isEmpty() ? f_player.oocName() : l_name);
}

static constexpr int LONGEST_NAME = 40;

// How a sentence speaks of the group: pair group "Defence".
static QString groupCalled(const QString &f_name) { return f_name.isEmpty() ? QStringLiteral("pair group") : QStringLiteral("pair group \"%1\"").arg(f_name); }

// Without a message nobody knows how they look.
static bool isVisible(const ClientIdentity &f_player) { return f_player.char_id >= 0 && !f_player.emote.isEmpty() && !f_player.iniswap.isEmpty(); }

PairGroups::PairGroups(const PlayerDirectory &f_players, const ServerSettings &f_settings, QObject *parent) :
    QObject(parent),
    m_players(f_players),
    m_settings(f_settings)
{}

PairGroups::Group *PairGroups::groupOf(int f_player) const
{
    const auto l_group = std::ranges::find_if(m_groups, [f_player](const auto &f_group) { return f_group->members.contains(f_player); });
    return l_group == m_groups.end() ? nullptr : l_group->get();
}

PairGroups::Group *PairGroups::groupThatInvited(int f_player) const
{
    const auto l_group = std::ranges::find_if(m_groups, [f_player](const auto &f_group) { return f_group->invited.contains(f_player); });
    return l_group == m_groups.end() ? nullptr : l_group->get();
}

PairGroups::Group *PairGroups::groupOfAdmin(const ClientIdentity &f_player, QString &f_problem) const
{
    Group *l_group = groupOf(f_player.id());
    if (!l_group) {
        f_problem = NO_GROUP;
        return nullptr;
    }
    if (l_group->admin != f_player.id()) {
        f_problem = QStringLiteral("Only %1 can do that in your pair group.").arg(names({l_group->admin}));
        return nullptr;
    }
    return l_group;
}

bool PairGroups::isOn() const { return m_settings.pair_groups(); }

QStringList PairGroups::layouts() const
{
    QStringList l_layouts{TOGETHER};
    for (const auto &[l_layout, l_is_on] : {std::pair(FOLLOW, m_settings.pair_follow()), std::pair(COMMENTARY, m_settings.pair_commentary()), std::pair(WIDE, m_settings.pair_wide())}) {
        if (l_is_on) {
            l_layouts.append(l_layout);
        }
    }
    return l_layouts;
}

QStringList PairGroups::features() const
{
    if (!m_settings.pair_groups()) {
        return {};
    }
    QStringList l_features{QStringLiteral("pair_groups")};
    for (const QString &l_layout : layouts()) {
        if (l_layout != TOGETHER) {
            l_features.append(QStringLiteral("pair_") + l_layout);
        }
    }
    return l_features;
}

QString PairGroups::layoutOf(const Group &f_group) const { return layouts().contains(f_group.layout) ? f_group.layout : TOGETHER; }

QString PairGroups::names(const QList<int> &f_players) const
{
    QStringList l_names;
    for (const int l_id : f_players) {
        if (const ClientIdentity *l_player = m_players.identityById(l_id)) {
            l_names.append(nameOf(*l_player));
        }
    }
    return l_names.join(QStringLiteral(", "));
}

Outcome PairGroups::invite(ClientIdentity &f_from, const QList<int> &f_players)
{
    if (!m_settings.pair_groups()) {
        return {false, "Pair groups are turned off on this server."};
    }
    Group *l_group = groupOf(f_from.id());
    if (l_group && l_group->admin != f_from.id()) {
        return {false, QStringLiteral("Only %1 can invite others to your pair group.").arg(names({l_group->admin}))};
    }
    if (const Group *l_inviting = groupThatInvited(f_from.id())) {
        // Both want the same, whichever of the members was picked.
        if (f_players.size() == 1 && l_inviting->members.contains(f_players.constFirst())) {
            return accept(f_from);
        }
        return {false, "Accept or deny the invitation that you have first."};
    }

    QList<ClientIdentity *> l_invited;
    for (const int l_id : f_players) {
        ClientIdentity *l_player = m_players.identityById(l_id);
        if (!l_player || l_player->areaId() != f_from.areaId()) {
            return {false, QStringLiteral("There is no player %1 in your area.").arg(l_id)};
        }
        if (l_player == &f_from) {
            return {false, "You cannot invite yourself."};
        }
        if (groupOf(l_id)) {
            return {false, nameOf(*l_player) + " is in a pair group already."};
        }
        if (groupThatInvited(l_id)) {
            return {false, nameOf(*l_player) + " has an invitation already."};
        }
        if (!l_invited.contains(l_player)) {
            l_invited.append(l_player);
        }
    }
    const qsizetype l_size = (l_group ? l_group->members.size() + l_group->invited.size() : 1) + l_invited.size();
    if (l_size > m_settings.pair_group_size()) {
        return {false, QStringLiteral("A pair group can have at most %1 players.").arg(m_settings.pair_group_size())};
    }
    if (l_invited.isEmpty()) {
        return {false, "Say whom you want to invite."};
    }

    if (!l_group) {
        const int l_id = f_from.id();
        m_groups.push_back(std::make_unique<Group>(Group{.name = std::exchange(f_from.next_group_name, QString()), .layout = TOGETHER, .admin = l_id, .focus = l_id, .members = {l_id}, .joined = {l_id}}));
        l_group = m_groups.back().get();
        watch(f_from);
    }
    const int l_seconds = m_settings.pair_invitation_time();
    QList<int> l_ids;
    for (ClientIdentity *l_player : std::as_const(l_invited)) {
        const int l_id = l_player->id();
        const int l_number = ++m_last_invitation;
        l_ids.append(l_id);
        l_group->invited.insert(l_id, l_number);
        watch(*l_player);
        QTimer::singleShot(l_seconds * 1000, this, [this, l_id, l_number] { endInvitation(l_id, l_number); });
        if (l_player->person().wants_pair_groups) {
            l_player->sendPacket(ao2::PairInvitationToClient{.player = f_from.id(), .name = nameOf(f_from), .layout = layoutOf(*l_group), .members = int(l_group->members.size()), .seconds = l_seconds, .group = l_group->name}.write());
        }
        else {
            l_player->sendServerMessage(QStringLiteral("%1 wants to pair with you%2. Choose them as your partner or type /accept within %3 seconds, or type /deny.").arg(nameOf(f_from), l_group->name.isEmpty() ? QString() : " in the " + groupCalled(l_group->name), QString::number(l_seconds)));
        }
    }
    showAll(*l_group);
    for (ClientIdentity *l_player : std::as_const(l_invited)) {
        if (l_player->is_partner_wanted && l_player->pairing_with == f_from.char_id) {
            l_player->sendServerMessage(accept(*l_player).text);
        }
    }
    return {true, "You invited " + names(l_ids) + "."};
}

Outcome PairGroups::accept(ClientIdentity &f_player)
{
    Group *l_group = groupThatInvited(f_player.id());
    if (!l_group) {
        return {false, NO_INVITATION};
    }
    tell(*l_group, nameOf(f_player) + " has joined your pair group.");
    l_group->invited.remove(f_player.id());
    l_group->members.append(f_player.id());
    l_group->joined.append(f_player.id());
    showAll(*l_group);
    return {true, "You are in a " + groupCalled(l_group->name) + " with " + names(l_group->members) + "."};
}

Outcome PairGroups::decline(ClientIdentity &f_player)
{
    Group *l_group = groupThatInvited(f_player.id());
    if (!l_group) {
        return {false, NO_INVITATION};
    }
    f_player.is_partner_wanted = false;
    takeOut(*l_group, f_player.id(), nameOf(f_player) + " does not want to pair.");
    return {true, "You declined the invitation."};
}

Outcome PairGroups::leave(ClientIdentity &f_player)
{
    Group *l_group = groupOf(f_player.id());
    if (!l_group) {
        return {false, NO_GROUP};
    }
    f_player.is_partner_wanted = false;
    takeOut(*l_group, f_player.id(), nameOf(f_player) + " has left your pair group.");
    return {true, "You left the pair group."};
}

ClientIdentity *PairGroups::playerAs(int f_character, const ClientIdentity &f_near) const
{
    const QList<int> l_ids = f_near.area()->identities();
    for (const int l_id : l_ids) {
        ClientIdentity *l_player = m_players.identityById(l_id);
        if (l_player && l_player != &f_near && f_character >= 0 && l_player->char_id == f_character) {
            return l_player;
        }
    }
    return nullptr;
}

Outcome PairGroups::choose(ClientIdentity &f_player, int f_character)
{
    static const Outcome l_nothing{true, QString()};
    // New clients invite players.
    if (f_player.person().wants_pair_groups || f_character == f_player.pairing_with) {
        return l_nothing;
    }
    const bool l_had_chosen = f_player.pairing_with >= 0;
    // Without that player it counts as no choice, until they are there.
    const ClientIdentity *l_partner = playerAs(f_character, f_player);
    f_player.pairing_with = l_partner ? f_character : -1;

    if (Group *l_group = groupOf(f_player.id())) {
        const bool l_is_same = l_partner && (l_group->members.contains(l_partner->id()) || l_group->invited.contains(l_partner->id()));
        // The client may have had that choice since before the group.
        if (l_is_same || !l_had_chosen) {
            return l_nothing;
        }
        leave(f_player);
    }
    f_player.is_partner_wanted = l_partner != nullptr;
    return l_partner ? invite(f_player, {l_partner->id()}) : l_nothing;
}

Outcome PairGroups::remove(ClientIdentity &f_admin, int f_player)
{
    QString l_problem;
    Group *l_group = groupOfAdmin(f_admin, l_problem);
    if (!l_group) {
        return {false, l_problem};
    }
    if (f_player == f_admin.id()) {
        return leave(f_admin);
    }
    if (!l_group->members.contains(f_player) && !l_group->invited.contains(f_player)) {
        return {false, "That player is not in your pair group."};
    }
    const QString l_name = names({f_player});
    takeOut(*l_group, f_player, l_name + " is no longer in your pair group.");
    if (ClientIdentity *l_player = m_players.identityById(f_player)) {
        l_player->sendServerMessage("You are no longer in the pair group of " + nameOf(f_admin) + ".");
    }
    return {true, QString()};
}

Outcome PairGroups::rename(ClientIdentity &f_player, const QString &f_name)
{
    const QString l_name = f_name.simplified();
    if (l_name.size() > LONGEST_NAME) {
        return {false, QStringLiteral("The name of a pair group can have at most %1 characters.").arg(LONGEST_NAME)};
    }
    if (isOn() && !groupOf(f_player.id())) {
        f_player.next_group_name = l_name;
        return {true, l_name.isEmpty() ? QStringLiteral("Your next pair group has no name.") : "Your next pair group is called \"" + l_name + "\"."};
    }
    QString l_problem;
    Group *l_group = groupOfAdmin(f_player, l_problem);
    if (!l_group) {
        return {false, l_problem};
    }
    if (l_name != l_group->name) {
        l_group->name = l_name;
        showAll(*l_group);
        tell(*l_group, l_name.isEmpty() ? QStringLiteral("Your pair group has no name now.") : "Your pair group is called \"" + l_name + "\" now.");
    }
    return {true, QString()};
}

Outcome PairGroups::changeLayout(ClientIdentity &f_admin, const QString &f_layout)
{
    QString l_problem;
    Group *l_group = groupOfAdmin(f_admin, l_problem);
    if (!l_group) {
        return {false, l_problem};
    }
    const QString l_layout = f_layout.toLower();
    if (!layouts().contains(l_layout)) {
        return {false, "The layouts are: " + layouts().join(QStringLiteral(", ")) + "."};
    }
    l_group->layout = l_layout;
    giveStageToFocus(*l_group);
    showAll(*l_group);
    tell(*l_group, "Your pair group is shown like this now: " + l_layout + ".");
    return {true, QString()};
}

void PairGroups::giveStageToFocus(const Group &f_group) const
{
    const ClientIdentity *l_focus = m_players.identityById(f_group.focus);
    Area *l_area = l_focus ? l_focus->area() : nullptr;
    // Whoever is not in the group keeps the stage.
    if (l_area && layoutOf(f_group) == COMMENTARY && isVisible(*l_focus) && f_group.members.contains(l_area->playerOnStage())) {
        l_area->setPlayerOnStage(f_group.focus);
    }
}

Outcome PairGroups::changeFocus(ClientIdentity &f_admin, int f_player)
{
    QString l_problem;
    Group *l_group = groupOfAdmin(f_admin, l_problem);
    if (!l_group) {
        return {false, l_problem};
    }
    if (!l_group->members.contains(f_player)) {
        return {false, "That player is not in your pair group."};
    }
    l_group->focus = f_player;
    giveStageToFocus(*l_group);
    showAll(*l_group);
    tell(*l_group, names({f_player}) + " has the main stage now.");
    return {true, QString()};
}

Outcome PairGroups::changeOrder(ClientIdentity &f_admin, int f_player, const QString &f_step)
{
    QString l_problem;
    Group *l_group = groupOfAdmin(f_admin, l_problem);
    if (!l_group) {
        return {false, l_problem};
    }
    if (l_group->members.size() == 2) {
        return {false, "With two players, everybody says it for themselves: in front or behind."};
    }
    const qsizetype l_from = l_group->members.indexOf(f_player);
    if (l_from < 0) {
        return {false, "That player is not in your pair group."};
    }
    const qsizetype l_last = l_group->members.size() - 1;
    const QHash<QString, qsizetype> l_places{{"front", 0}, {"back", l_last}, {"up", std::max<qsizetype>(l_from - 1, 0)}, {"down", std::min(l_from + 1, l_last)}};
    if (!l_places.contains(f_step)) {
        return {false, "Say front, back, up or down."};
    }
    l_group->members.move(l_from, l_places.value(f_step));
    showAll(*l_group);
    return {true, "From front to back: " + names(l_group->members) + "."};
}

QString PairGroups::describe(const ClientIdentity &f_player) const
{
    if (const Group *l_group = groupOf(f_player.id())) {
        QString l_text = QStringLiteral("Your %1 (%2), from front to back: %3. Admin: %4.").arg(groupCalled(l_group->name), layoutOf(*l_group), names(l_group->members), names({l_group->admin}));
        if (!l_group->invited.isEmpty()) {
            l_text += " Invited: " + names(l_group->invited.keys()) + ".";
        }
        return l_text;
    }
    if (const Group *l_group = groupThatInvited(f_player.id())) {
        return names({l_group->admin}) + " wants to pair with you. Type /accept or /deny.";
    }
    return NO_GROUP;
}

// An action that fails puts a player back into their area, so what counts is
// where they are once it is over.
void PairGroups::watch(const ClientIdentity &f_player)
{
    const int l_id = f_player.id();
    disconnect(&f_player, nullptr, this, nullptr);
    connect(&f_player, &ClientIdentity::areaIdChanged, this, [this, l_id] { hasMoved(l_id); }, Qt::QueuedConnection);
    connect(&f_player, &QObject::destroyed, this, [this, l_id] { hasMoved(l_id); });
}

void PairGroups::hasMoved(int f_player)
{
    Group *l_group = groupOf(f_player);
    l_group = l_group ? l_group : groupThatInvited(f_player);
    if (!l_group) {
        return;
    }
    const ClientIdentity *l_player = m_players.identityById(f_player);
    const QList<int> l_others = l_group->members + l_group->invited.keys();
    const auto l_is_elsewhere = [&](int f_other) {
        const ClientIdentity *l_other = m_players.identityById(f_other);
        return f_other != f_player && l_other && l_player && l_other->areaId() != l_player->areaId();
    };
    if (!l_player || std::ranges::any_of(l_others, l_is_elsewhere)) {
        takeOut(*l_group, f_player, (l_player ? nameOf(*l_player) : QStringLiteral("Somebody")) + " has left your pair group.");
    }
}

void PairGroups::endInvitation(int f_player, int f_number)
{
    Group *l_group = groupThatInvited(f_player);
    if (l_group && l_group->invited.value(f_player) == f_number) {
        takeOut(*l_group, f_player, names({f_player}) + " did not answer.");
    }
}

// Also for somebody who was only invited, or who is gone.
void PairGroups::takeOut(Group &f_group, int f_player, const QString &f_reason)
{
    ClientIdentity *l_player = m_players.identityById(f_player);
    if (f_group.invited.remove(f_player) > 0) {
        if (l_player && l_player->person().wants_pair_groups) {
            l_player->sendPacket(ao2::PairInvitationToClient{}.write());
        }
    }
    else {
        f_group.members.removeOne(f_player);
        f_group.joined.removeOne(f_player);
        f_group.spoke.removeOne(f_player);
        if (l_player) {
            show(*l_player);
        }
    }
    if (f_group.members.isEmpty()) {
        // Whoever was invited by them has nobody to pair with.
        const QList<int> l_invited = f_group.invited.keys();
        for (const int l_id : l_invited) {
            ClientIdentity *l_other = m_players.identityById(l_id);
            if (l_other && l_other->person().wants_pair_groups) {
                l_other->sendPacket(ao2::PairInvitationToClient{}.write());
            }
        }
        std::erase_if(m_groups, [&f_group](const auto &f_other) { return f_other.get() == &f_group; });
        return;
    }
    if (!f_group.members.contains(f_group.admin)) {
        f_group.admin = f_group.joined.first();
    }
    if (!f_group.members.contains(f_group.focus)) {
        f_group.focus = f_group.admin;
    }
    tell(f_group, f_reason);
    showAll(f_group);
    endIfAlone(f_group);
}

void PairGroups::endIfAlone(Group &f_group)
{
    if (f_group.members.size() > 1 || !f_group.invited.isEmpty()) {
        return;
    }
    const int l_last = f_group.members.first();
    std::erase_if(m_groups, [&f_group](const auto &f_other) { return f_other.get() == &f_group; });
    if (ClientIdentity *l_player = m_players.identityById(l_last)) {
        show(*l_player);
        l_player->sendServerMessage("Your pair group is over.");
    }
}

void PairGroups::tell(const Group &f_group, const QString &f_text) const
{
    for (const int l_id : f_group.members) {
        if (ClientIdentity *l_player = m_players.identityById(l_id)) {
            l_player->sendServerMessage(f_text);
        }
    }
}

void PairGroups::showAll(const Group &f_group) const
{
    for (const int l_id : f_group.members) {
        if (ClientIdentity *l_player = m_players.identityById(l_id)) {
            show(*l_player);
        }
    }
}

void PairGroups::moveTo(ClientIdentity &f_player, const ao2::PairPlaceToServer &f_place) const
{
    const QString l_flipping = f_place.is_flipped ? QStringLiteral("1") : QStringLiteral("0");
    if (!isOn() || !groupOf(f_player.id()) || (f_player.next_offset == f_place.offset && f_player.next_flipping == l_flipping)) {
        return;
    }
    f_player.next_offset = f_place.offset;
    f_player.next_flipping = l_flipping;
    showMoved(f_player);
}

void PairGroups::showMoved(const ClientIdentity &f_player) const
{
    if (const Group *l_group = groupOf(f_player.id())) {
        showAll(*l_group);
    }
}

void PairGroups::show(ClientIdentity &f_player) const
{
    if (!f_player.person().wants_pair_groups) {
        return;
    }
    ao2::PairGroupToClient l_packet;
    if (const Group *l_group = groupOf(f_player.id())) {
        l_packet = {.layout = layoutOf(*l_group), .admin = l_group->admin, .focus = l_group->focus, .name = l_group->name, .members = {}};
        const QList<int> l_all = l_group->members + l_group->invited.keys();
        for (const int l_id : l_all) {
            const ClientIdentity *l_member = m_players.identityById(l_id);
            const bool l_is_invited = l_group->invited.contains(l_id);
            const bool l_is_known = l_member && !l_is_invited;
            l_packet.members.append({.player = l_id, .offset = l_is_known ? l_member->next_offset : QString(), .is_flipped = l_is_known && l_member->next_flipping == QLatin1String("1"), .is_invited = l_is_invited});
        }
    }
    f_player.sendPacket(l_packet.write());
}

std::optional<PairScene> PairGroups::sceneOf(const ClientIdentity &f_speaker, bool f_is_in_front) const
{
    const Group *l_group = m_settings.pair_groups() ? groupOf(f_speaker.id()) : nullptr;
    if (!l_group || l_group->members.size() < 2) {
        return std::nullopt;
    }
    PairScene l_scene;
    const QString l_layout = layoutOf(*l_group);
    l_scene.packet = {.layout = l_layout, .focus = l_group->focus, .speaker = f_speaker.id(), .members = {}};
    // Nobody comments on what others say.
    const Area *l_area = f_speaker.area();
    l_scene.is_comment = l_layout == COMMENTARY && l_group->focus != f_speaker.id() && l_area && l_area->playerOnStage() == l_group->focus;
    if (l_layout == COMMENTARY && !l_scene.is_comment) {
        l_scene.packet.focus = f_speaker.id();
    }
    l_scene.is_speaker_in_the_middle = l_layout == FOLLOW;

    QList<int> l_order = l_group->members;
    if (l_order.size() == 2) {
        l_order.move(l_order.indexOf(f_speaker.id()), f_is_in_front ? 0 : 1);
    }
    for (const int l_id : std::as_const(l_order)) {
        const ClientIdentity *l_member = m_players.identityById(l_id);
        if (l_id == f_speaker.id()) {
            l_scene.packet.members.append({.player = l_id});
        }
        else if (l_member && l_member->areaId() == f_speaker.areaId() && isVisible(*l_member)) {
            l_scene.packet.members.append({.player = l_id, .name = l_member->iniswap, .emote = l_member->emote, .position = l_member->pos, .offset = l_member->offset, .is_flipped = l_member->flipping == QLatin1String("1"), .look = l_member->look});
        }
    }
    if (l_layout == COMMENTARY) {
        return l_scene;
    }
    // The one who spoke last, or else anybody who has spoken before the group.
    const QList<int> l_candidates = l_group->spoke + l_order;
    for (const int l_id : l_candidates) {
        const ClientIdentity *l_member = m_players.identityById(l_id);
        // As in every pair, only somebody at the same position.
        const bool l_fits = l_member && l_id != f_speaker.id() && l_member->areaId() == f_speaker.areaId() && isVisible(*l_member);
        if (l_fits && l_member->pos == f_speaker.pos) {
            l_scene.partner = l_member;
            l_scene.is_speaker_in_front = l_order.indexOf(f_speaker.id()) < l_order.indexOf(l_id);
            break;
        }
    }
    return l_scene;
}

bool PairGroups::isCommentAllowed(const ClientIdentity &f_speaker) const
{
    const Group *l_group = groupOf(f_speaker.id());
    return l_group && l_group->next_comment.hasExpired();
}

void PairGroups::hasSpoken(const ClientIdentity &f_speaker, bool f_is_comment)
{
    Group *l_group = groupOf(f_speaker.id());
    if (!l_group) {
        return;
    }
    l_group->spoke.removeOne(f_speaker.id());
    l_group->spoke.prepend(f_speaker.id());
    if (f_is_comment) {
        l_group->next_comment.setRemainingTime(m_settings.message_floodguard());
    }
}

} // namespace akashi
