#pragma once

#include "akashi_core_export.h"
#include "core/actions.h"

#include <QObject>
#include <QString>
#include <QVariantList>

namespace akashi {

class PlayerDirectory;

// All the evidence of an area that this client may see.
Packet evidenceList(const Area &f_area, const ClientIdentity &f_identity);

struct AKASHI_CORE_EXPORT NewEvidence
{
    Q_GADGET
    Q_PROPERTY(QString name MEMBER name)
    Q_PROPERTY(QString description MEMBER description)
    Q_PROPERTY(QString image MEMBER image)

  public:
    QString name;
    QString description;
    QString image;
};

// A number is the place in the list of the one who acts, and starts at 1. A
// player does not see hidden evidence, so it counts differently for everybody.
struct AKASHI_CORE_EXPORT EvidenceEdit
{
    Q_GADGET
    Q_PROPERTY(int number MEMBER number)
    Q_PROPERTY(QString name MEMBER name)
    Q_PROPERTY(QString description MEMBER description)
    Q_PROPERTY(QString image MEMBER image)

  public:
    int number = 0;
    QString name;
    QString description;
    QString image;
};

struct AKASHI_CORE_EXPORT EvidenceRemoval
{
    Q_GADGET
    Q_PROPERTY(int number MEMBER number)

  public:
    int number = 0;
};

struct AKASHI_CORE_EXPORT EvidenceSwap
{
    Q_GADGET
    Q_PROPERTY(QVariantList indexes MEMBER indexes)

  public:
    // Two places in the whole list, which start at 0.
    QVariantList indexes;
};

struct AKASHI_CORE_EXPORT EvidenceAccess
{
    Q_GADGET
    Q_PROPERTY(QString access MEMBER access)

  public:
    QString access; // ffa, cm, mod or hidden_cm
};

// Everything that changes the evidence of an area. Who may do that is up to the
// rules of the area, like check_evidence_access.
class AKASHI_CORE_EXPORT EvidenceActions
{
  public:
    EvidenceActions(Actions &f_actions, const PlayerDirectory &f_players);

    Outcome add(const Actor &f_actor, int f_area_id, NewEvidence f_new);
    Outcome edit(const Actor &f_actor, int f_area_id, EvidenceEdit f_edit);
    Outcome remove(const Actor &f_actor, int f_area_id, EvidenceRemoval f_removal);
    Outcome swap(const Actor &f_actor, int f_area_id, EvidenceSwap f_swap);
    Outcome changeAccess(const Actor &f_actor, int f_area_id, EvidenceAccess f_access);

  private:
    // Does the change and sends everybody in the area their new list.
    template <typename T>
    Outcome run(const ActionKind &f_kind, const Actor &f_actor, int f_area_id, T &f_values, const std::function<Refusal(Action &)> &f_change);
    // The place in the whole list, or -1.
    int indexOf(const Actor &f_actor, const Area &f_area, int f_number) const;

    Actions &m_actions;
    const PlayerDirectory &m_players;
};

} // namespace akashi
