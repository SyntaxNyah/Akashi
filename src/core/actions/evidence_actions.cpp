#include "core/actions/evidence_actions.h"

#include "akashi/permissions.h"
#include "core/client_identity.h"
#include "core/player_directory.h"
#include "protocol/ao2/evidence.h"
#include "world/area.h"

namespace akashi {

static const QString ADD_EVIDENCE = QStringLiteral("add_evidence");
static const QString EDIT_EVIDENCE = QStringLiteral("edit_evidence");
static const QString REMOVE_EVIDENCE = QStringLiteral("remove_evidence");
static const QString SWAP_EVIDENCE = QStringLiteral("swap_evidence");
static const QString CHANGE_EVIDENCE_ACCESS = QStringLiteral("change_evidence_access");

Packet evidenceList(const Area &f_area, const ClientIdentity &f_identity)
{
    return ao2::EvidenceListToClient{.evidence = f_area.visibleEvidence(f_identity.canPerform(permission::area_cm), f_identity.pos)}.write();
}

EvidenceActions::EvidenceActions(Actions &f_actions, const PlayerDirectory &f_players) :
    m_actions(f_actions),
    m_players(f_players)
{
    m_actions.add<NewEvidence>(ADD_EVIDENCE, std::bind_front(&EvidenceActions::add, this));
    m_actions.add<EvidenceEdit>(EDIT_EVIDENCE, std::bind_front(&EvidenceActions::edit, this));
    m_actions.add<EvidenceRemoval>(REMOVE_EVIDENCE, std::bind_front(&EvidenceActions::remove, this));
    m_actions.add<EvidenceSwap>(SWAP_EVIDENCE, std::bind_front(&EvidenceActions::swap, this));
    m_actions.add<EvidenceAccess>(CHANGE_EVIDENCE_ACCESS, std::bind_front(&EvidenceActions::changeAccess, this));
}

template <typename T>
Outcome EvidenceActions::run(const QString &f_name, const Actor &f_actor, int f_area_id, T &f_values, const std::function<Refusal(Action &)> &f_change)
{
    const Area *l_area = nullptr;
    const auto l_change = [&](Action &f_action) -> Refusal {
        l_area = &f_action.area();
        return f_change(f_action);
    };
    const auto l_packets = [&](const T &, const ClientIdentity &f_receiver) -> QList<Packet> { return {evidenceList(*l_area, f_receiver)}; };
    return m_actions.run(f_name, f_actor, f_area_id, f_values, noPermissionNeeded, l_change, l_packets);
}

int EvidenceActions::indexOf(const Actor &f_actor, const Area &f_area, int f_number) const
{
    const ClientIdentity *l_identity = m_players.identityById(f_actor.client_identity_id);
    // The server and plugins see everything.
    return f_area.evidenceIndexByVisibleIndex(f_number, l_identity ? l_identity->pos : QString(), !l_identity || l_identity->canPerform(permission::area_cm));
}

Outcome EvidenceActions::add(const Actor &f_actor, int f_area_id, NewEvidence f_new)
{
    return run(ADD_EVIDENCE, f_actor, f_area_id, f_new, [&](Action &f_action) -> Refusal {
        Area &l_area = f_action.area();
        l_area.appendEvidence({f_new.name, l_area.taggedEvidenceDescription(f_new.description), f_new.image});
        return std::nullopt;
    });
}

Outcome EvidenceActions::edit(const Actor &f_actor, int f_area_id, EvidenceEdit f_edit)
{
    return run(EDIT_EVIDENCE, f_actor, f_area_id, f_edit, [&](Action &f_action) -> Refusal {
        Area &l_area = f_action.area();
        const int l_index = indexOf(f_actor, l_area, f_edit.number);
        if (l_index < 0) {
            return "There is no such evidence.";
        }
        l_area.replaceEvidence(l_index, {f_edit.name, l_area.taggedEvidenceDescription(f_edit.description), f_edit.image});
        return std::nullopt;
    });
}

Outcome EvidenceActions::remove(const Actor &f_actor, int f_area_id, EvidenceRemoval f_removal)
{
    return run(REMOVE_EVIDENCE, f_actor, f_area_id, f_removal, [&](Action &f_action) -> Refusal {
        const int l_index = indexOf(f_actor, f_action.area(), f_removal.number);
        if (l_index < 0) {
            return "There is no such evidence.";
        }
        f_action.area().deleteEvidence(l_index);
        return std::nullopt;
    });
}

Outcome EvidenceActions::swap(const Actor &f_actor, int f_area_id, EvidenceSwap f_swap)
{
    return run(SWAP_EVIDENCE, f_actor, f_area_id, f_swap, [&](Action &f_action) -> Refusal {
        const int l_count = f_action.area().evidence().size();
        if (l_count == 0) {
            return "No evidence in area.";
        }
        const auto l_place = [&](int f_which) {
            bool l_is_number = false;
            const int l_index = f_swap.indexes.value(f_which).toInt(&l_is_number);
            return l_is_number && l_index < l_count ? l_index : -1;
        };
        const int l_first = l_place(0);
        const int l_second = l_place(1);
        if (l_first < 0 || l_second < 0) {
            return "Unable to swap evidence. Evidence ID out of range.";
        }
        f_action.area().swapEvidence(l_first, l_second);
        f_action.answer("The evidence " + QString::number(l_first) + " and " + QString::number(l_second) + " have been swapped.");
        return std::nullopt;
    });
}

Outcome EvidenceActions::changeAccess(const Actor &f_actor, int f_area_id, EvidenceAccess f_access)
{
    return run(CHANGE_EVIDENCE_ACCESS, f_actor, f_area_id, f_access, [&](Action &f_action) -> Refusal {
        const auto l_access = EvidenceStore::accessNamed(f_access.access);
        if (!l_access) {
            return "The evidence mod has to be one of these: ffa, cm, mod, hidden_cm.";
        }
        f_action.area().setEvidenceAccess(*l_access);
        f_action.answer("Changed evidence mod.");
        return std::nullopt;
    });
}

} // namespace akashi
