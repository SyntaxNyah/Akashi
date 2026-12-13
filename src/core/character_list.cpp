#include "core/character_list.h"

namespace akashi {

CharacterList::CharacterList(const QStringList &f_names) :
    m_names(f_names)
{
    for (int i = m_names.size() - 1; i >= 0; --i) {
        m_ids.insert(m_names[i].toLower(), i); // the first one of a name counts
    }
}

int CharacterList::idOf(const QString &f_name) const
{
    return m_ids.value(f_name.toLower(), -1);
}

} // namespace akashi
