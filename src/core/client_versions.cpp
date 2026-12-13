#include "core/client_versions.h"

#include "akashi/logging_categories.h"
#include "settings/config_store.h"
#include "shared/convert.h"

#include <QRegularExpression>
#include <QStringList>

#include <algorithm>

namespace akashi {

static const QString EVERY_OTHER = QStringLiteral("*");

static const ClientVersionRule *findRule(const QList<ClientVersionRule> &f_rules, const QString &f_client)
{
    const auto l_rule = std::find_if(f_rules.begin(), f_rules.end(), [&](const ClientVersionRule &f_rule) { return f_rule.client.compare(f_client, Qt::CaseInsensitive) == 0; });
    return l_rule == f_rules.end() ? nullptr : &*l_rule;
}

static QString refusalOfOthers() { return QStringLiteral("{software} cannot be used on this server. These clients can: {clients}."); }

static QStringList allowedClients(const QList<ClientVersionRule> &f_rules)
{
    QStringList l_names;
    for (const ClientVersionRule &l_rule : f_rules) {
        if (l_rule.is_allowed) {
            l_names.append(l_rule.client);
        }
    }
    return l_names;
}

// Returns what is wrong with the entry, or nothing.
static QString readEntry(const QVariant &f_entry, ClientVersionRule &f_rule)
{
    if (f_entry.typeId() != QMetaType::QVariantMap) {
        return QStringLiteral("it has to look like {\"client\": \"AO2\", \"minimum\": \"2.10.0\"}");
    }
    const QVariantMap l_entry = f_entry.toMap();
    static const QStringList s_known{QStringLiteral("client"), QStringLiteral("minimum"), QStringLiteral("allowed"), QStringLiteral("message")};
    for (auto l_field = l_entry.keyBegin(); l_field != l_entry.keyEnd(); ++l_field) {
        if (!s_known.contains(*l_field)) {
            return QStringLiteral("\"%1\" is unknown, use %2").arg(*l_field, s_known.join(QStringLiteral(", ")));
        }
    }
    f_rule.client = l_entry.value(QStringLiteral("client")).toString().trimmed();
    if (f_rule.client.isEmpty()) {
        return QStringLiteral("\"client\" is missing");
    }
    // Who is not in the list is refused, so * is usually there for its message.
    const bool l_is_usually_allowed = f_rule.client != EVERY_OTHER || l_entry.contains(QStringLiteral("minimum"));
    const QVariant l_allowed = l_entry.value(QStringLiteral("allowed"), l_is_usually_allowed);
    if (l_allowed.typeId() != QMetaType::Bool) {
        return QStringLiteral("\"allowed\" has to be true or false");
    }
    f_rule.is_allowed = l_allowed.toBool();
    if (l_entry.contains(QStringLiteral("minimum"))) {
        // Without quotes 2.10 would be the number 2.1.
        const QVariant l_minimum = l_entry.value(QStringLiteral("minimum"));
        static const QRegularExpression s_version(QStringLiteral("^\\d+(\\.\\d+)*$"));
        if (l_minimum.typeId() != QMetaType::QString || !s_version.match(l_minimum.toString()).hasMatch()) {
            return QStringLiteral("\"minimum\" has to be a version in quotes, like \"2.10.0\"");
        }
        f_rule.minimum = QVersionNumber::fromString(l_minimum.toString());
    }
    f_rule.message = l_entry.value(QStringLiteral("message")).toString();
    if (f_rule.message.isEmpty()) {
        f_rule.message = f_rule.is_allowed ? QStringLiteral("Your client ({software} {version}) is too old for this server. Please update it to version {minimum} or newer.")
                                           : refusalOfOthers();
    }
    return {};
}

std::optional<QList<ClientVersionRule>> readClientVersions(const QVariantList &f_entries, QString &f_error)
{
    QList<ClientVersionRule> l_rules;
    for (const QVariant &l_entry : f_entries) {
        ClientVersionRule l_rule;
        QString l_problem = readEntry(l_entry, l_rule);
        if (l_problem.isEmpty() && findRule(l_rules, l_rule.client)) {
            l_problem = QStringLiteral("there is already one for %1").arg(l_rule.client);
        }
        if (!l_problem.isEmpty()) {
            f_error = QStringLiteral("Entry %1 of client_versions: %2.").arg(l_rules.size() + 1).arg(l_problem);
            return std::nullopt;
        }
        l_rules.append(l_rule);
    }
    if (!l_rules.isEmpty() && allowedClients(l_rules).isEmpty()) {
        f_error = QStringLiteral("client_versions allows no client, so nobody could join. Clients that are not in the list are refused too.");
        return std::nullopt;
    }
    return l_rules;
}

bool areClientVersions(const QVariant &f_value)
{
    QString l_error;
    if (readClientVersions(f_value.toList(), l_error)) {
        return true;
    }
    qCCritical(akashiConfig).noquote() << l_error;
    return false;
}

std::optional<QString> refuseClient(const QList<ClientVersionRule> &f_rules, const QString &f_software, const QString &f_version)
{
    if (f_rules.isEmpty()) {
        return std::nullopt;
    }
    const ClientVersionRule l_no_rule{.client = EVERY_OTHER, .minimum = {}, .is_allowed = false, .message = refusalOfOthers()};
    const ClientVersionRule *l_rule = f_software.isEmpty() ? nullptr : findRule(f_rules, f_software);
    if (!l_rule) {
        l_rule = findRule(f_rules, EVERY_OTHER);
    }
    if (!l_rule) {
        l_rule = &l_no_rule;
    }
    // Versions like 2.10.0-beta1 count as 2.10.0.
    static const QRegularExpression s_number(QStringLiteral("\\d+(?:\\.\\d+)+"));
    const QVersionNumber l_version = QVersionNumber::fromString(s_number.match(f_version).captured()).normalized();
    if (l_rule->is_allowed && l_version >= l_rule->minimum.normalized()) {
        return std::nullopt;
    }
    // What the client says is put in once and not read again, so it cannot
    // bring placeholders.
    static const QRegularExpression s_placeholder(QStringLiteral("\\{(software|version|minimum|clients)\\}"));
    QString l_message;
    qsizetype l_from = 0;
    for (const QRegularExpressionMatch &l_match : s_placeholder.globalMatch(l_rule->message)) {
        const QString l_name = l_match.captured(1);
        l_message += l_rule->message.mid(l_from, l_match.capturedStart() - l_from);
        if (l_name == QLatin1String("software")) {
            l_message += f_software.isEmpty() ? QStringLiteral("An unknown client") : f_software;
        }
        else if (l_name == QLatin1String("version")) {
            l_message += f_version.isEmpty() ? QStringLiteral("unknown") : f_version;
        }
        else {
            l_message += l_name == QLatin1String("minimum") ? l_rule->minimum.toString() : allowedClients(f_rules).join(QStringLiteral(", "));
        }
        l_from = l_match.capturedEnd();
    }
    return l_message + l_rule->message.mid(l_from);
}

void convertWebaoEnable(ConfigStore &f_store)
{
    const QString l_file = QStringLiteral("config");
    const QString l_old = QStringLiteral("Options/webao_enable");
    const QString l_new = QStringLiteral("Options/client_versions");
    QSettings *l_settings = f_store.settings(l_file);
    if (!l_settings->contains(l_old)) {
        return;
    }
    const bool l_is_enabled = convertValue(l_settings->value(l_old), QMetaType::Bool).value_or(true).toBool();
    // With a list the administrator already decided.
    const bool l_needs_list = !l_is_enabled && f_store.value(l_file, l_new).toList().isEmpty();
    if (l_needs_list) {
        f_store.setValue(l_file, l_new, QVariantList{QVariantMap{{QStringLiteral("client"), QStringLiteral("webAO")}, {QStringLiteral("allowed"), false}, {QStringLiteral("message"), QStringLiteral("WebAO is disabled on this server.")}}, QVariantMap{{QStringLiteral("client"), EVERY_OTHER}, {QStringLiteral("allowed"), true}}});
    }
    l_settings->remove(l_old);
    l_settings->sync();
    qCInfo(akashiConfig) << "webao_enable was replaced by client_versions in config.json, which decides who may join.";
}

} // namespace akashi
