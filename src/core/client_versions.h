#pragma once

#include "akashi_core_export.h"

#include <QList>
#include <QString>
#include <QVariant>
#include <QVersionNumber>

#include <optional>

namespace akashi {

class ConfigStore;

// Which versions of one client program may join.
struct ClientVersionRule
{
    QString client;         // * for every client without a rule of its own
    QVersionNumber minimum; // empty accepts every version
    bool is_allowed = true; // false refuses every version
    QString message;        // can contain {software}, {version}, {minimum} and {clients}
};

// Reads the setting client_versions, a list of entries like
// {"client": "AO2", "minimum": "2.10.0", "message": "Please update."}. An entry
// with "allowed": false refuses the client with its own message. The entry of *
// does so by itself, unless it has a minimum or "allowed": true. f_error says what
// makes no sense.
AKASHI_CORE_EXPORT std::optional<QList<ClientVersionRule>> readClientVersions(const QVariantList &f_entries, QString &f_error);
AKASHI_CORE_EXPORT bool areClientVersions(const QVariant &f_value); // for the setting, logs what is wrong

// Why this client may not join, or nothing when it may. Without rules every
// client may, otherwise only those that have one or fall under *. f_software is
// empty when the client did not say what it is, so only * counts for it.
AKASHI_CORE_EXPORT std::optional<QString> refuseClient(const QList<ClientVersionRule> &f_rules, const QString &f_software, const QString &f_version);

// Older servers had the setting webao_enable. Turns it into an entry of
// client_versions and takes it out of the file.
AKASHI_CORE_EXPORT void convertWebaoEnable(ConfigStore &f_store);

} // namespace akashi
