#pragma once

// Server internals: this can change with any server build. A plugin that
// includes it lists "internals" in its plugin.json and is rebuilt with every
// server.

#include <QString>

#include <algorithm>
#include <utility>

namespace akashi {

// A registry whose entries belong to whoever added them. Every service that
// takes things from plugins derives from this too: ServiceRegistry finds
// them by it when a plugin stops, so a new registry is swept without being
// added to any list.
class OwnedRegistry
{
  public:
    virtual ~OwnedRegistry() = default;

    // Removes everything the owner added. Afterwards nothing here may point
    // into the owner's code.
    virtual void unregisterAll(const QString &f_owner_id) = 0;
};

// Removes the entries of one owner from a list or a hash. The entries need an
// owner_id member.
template <typename Container>
void removeOwnedBy(Container &f_entries, const QString &f_owner_id)
{
    if constexpr (requires { typename Container::key_type; }) {
        f_entries.removeIf([&f_owner_id](const std::pair<const typename Container::key_type &, typename Container::mapped_type &> &f_item) {
            return f_item.second.owner_id == f_owner_id;
        });
    }
    else {
        f_entries.removeIf([&f_owner_id](const typename Container::value_type &f_entry) { return f_entry.owner_id == f_owner_id; });
    }
}

// The same for a hash of lists. A list that ends up empty leaves the hash.
template <typename Hash>
void removeOwnedFromLists(Hash &f_lists, const QString &f_owner_id)
{
    for (auto l_list = f_lists.begin(); l_list != f_lists.end();) {
        removeOwnedBy(*l_list, f_owner_id);
        l_list = l_list->isEmpty() ? f_lists.erase(l_list) : std::next(l_list);
    }
}

// Adds an entry to a list sorted by the entries' order member, behind those
// with the same order: they keep the sequence they were added in.
template <typename List>
void insertByOrder(List &f_entries, typename List::value_type f_entry)
{
    const auto l_at = std::upper_bound(f_entries.cbegin(), f_entries.cend(), f_entry.order,
                                       [](int f_order, const typename List::value_type &f_other) { return f_order < f_other.order; });
    f_entries.insert(l_at, std::move(f_entry));
}

} // namespace akashi
