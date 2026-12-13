#pragma once

#include "akashi_core_export.h"

#include <QHash>
#include <QString>
#include <QStringList>

namespace akashi {

// The characters of the server. The place in the list is the character's id.
class AKASHI_CORE_EXPORT CharacterList
{
  public:
    CharacterList() = default;
    explicit CharacterList(const QStringList &f_names);

    const QStringList &names() const { return m_names; }
    int count() const { return m_names.size(); }
    // -1 when there is no such character.
    int idOf(const QString &f_name) const;
    // Empty when there is no such character.
    QString nameOf(int f_id) const { return m_names.value(f_id); }

  private:
    QStringList m_names;
    QHash<QString, int> m_ids; // by lower case name
};

} // namespace akashi
