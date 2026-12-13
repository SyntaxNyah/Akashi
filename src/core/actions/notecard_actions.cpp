#include "core/actions/notecard_actions.h"

#include "core/actions/ooc_chat_actions.h"
#include "world/area.h"

namespace akashi {

static const ActionKind WRITE_NOTECARD{.name = QStringLiteral("write_notecard")};
static const ActionKind REVEAL_NOTECARDS{.name = QStringLiteral("reveal_notecards")};

NotecardActions::NotecardActions(Actions &f_actions, const ServerSettings &f_settings) :
    m_actions(f_actions),
    m_settings(f_settings)
{
    m_actions.add<Notecard>(WRITE_NOTECARD, std::bind_front(&NotecardActions::write, this));
    m_actions.add<NotecardReveal>(REVEAL_NOTECARDS, std::bind_front(&NotecardActions::reveal, this));
}

Outcome NotecardActions::write(const Actor &f_actor, int f_area_id, Notecard f_card)
{
    const auto l_change = [&](Action &f_action) -> Refusal {
        // A null text is what removes it.
        f_action.area().addNotecard(f_actor.characterOrName(), f_card.text.isEmpty() ? QString() : f_card.text);
        return std::nullopt;
    };
    const auto l_packets = [&](const Notecard &, const ClientIdentity &) -> QList<Packet> {
        return {serverMessage(m_settings, f_actor.characterOrName() + (f_card.text.isEmpty() ? " erased their note card." : " wrote a note card."))};
    };
    return m_actions.run(WRITE_NOTECARD, f_actor, f_area_id, f_card, noPermissionNeeded, l_change, l_packets);
}

Outcome NotecardActions::reveal(const Actor &f_actor, int f_area_id, NotecardReveal f_reveal)
{
    const auto l_change = [&](Action &f_action) -> Refusal {
        f_reveal.cards = f_action.area().takeNotecards().join(QString());
        return f_reveal.cards.isEmpty() ? Refusal("There are no cards to reveal in this area.") : std::nullopt;
    };
    const auto l_packets = [&](const NotecardReveal &f_seen, const ClientIdentity &) -> QList<Packet> {
        return {serverMessage(m_settings, "Note cards have been revealed.\n" + f_seen.cards)};
    };
    return m_actions.run(REVEAL_NOTECARDS, f_actor, f_area_id, f_reveal, noPermissionNeeded, l_change, l_packets);
}

} // namespace akashi
