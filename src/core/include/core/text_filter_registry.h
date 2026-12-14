#pragma once

// Server internals: this can change with any server build. A plugin that
// includes it lists "internals" in its plugin.json and is rebuilt with every
// server.

#include "akashi/service.h"
#include "akashi/text_filter.h"
#include "akashi_core_export.h"
#include "shared/owned_registry.h"

#include <QList>
#include <QSet>
#include <QString>

class QThread;

namespace akashi {

class ClientIdentity;

class AKASHI_CORE_EXPORT TextFilterRegistry : public Service, public OwnedRegistry
{
  public:
    TextFilterRegistry();

    QString serviceId() const override;
    ServiceVersion serviceVersion() const override;

    // A filter runs only on the channels it registers for; the default
    // keeps every existing filter IC-only. An id registers once - a
    // second registration is refused with a warning and the first owner
    // keeps the filter.
    void registerFilter(const QString &f_id, int f_order, TextFilterFn f_filter,
                        bool f_always_active, const QString &f_owner = {},
                        const QSet<TextChannel> &f_channels = {TextChannel::Ic});

    // The same, for a filter that needs to know who is speaking.
    void registerFilter(const QString &f_id, int f_order, ContextTextFilterFn f_filter,
                        bool f_always_active, const QString &f_owner = {},
                        const QSet<TextChannel> &f_channels = {TextChannel::Ic});

    void unregisterAll(const QString &f_owner) override;

    std::optional<QString> apply(const QString &f_text, const QSet<QString> &f_active_ids,
                                 TextChannel f_channel = TextChannel::Ic,
                                 const TextFilterContext &f_context = {}) const;

    // What the punishments of somebody make of their text, or nothing when a
    // filter took it.
    std::optional<QString> apply(const ClientIdentity &f_identity, const QString &f_text, TextChannel f_channel) const;

    // Runs one named filter alone, ignoring channels and active sets; the
    // apply_filter rule action reaches single filters through this. An
    // unknown id leaves the text unchanged.
    std::optional<QString> applyFilter(const QString &f_id, const QString &f_text) const;

    bool hasFilter(const QString &f_id) const;

  private:
    struct Entry
    {
        QString id;
        int order;
        ContextTextFilterFn filter;
        bool always_active;
        QString owner_id;
        QSet<TextChannel> channels;
    };

    QList<Entry> m_entries;
    QThread *m_owner_thread;
};

} // namespace akashi
