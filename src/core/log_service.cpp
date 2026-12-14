#include "core/log_service.h"

#include "akashi/logging_categories.h"
#include "settings/config_store.h"

#include <QRegularExpression>
#include <QSettings>

namespace akashi {

static const QHash<QString, QString> &defaultTemplates()
{
    static const QHash<QString, QString> s_templates = {
        {"ic", QStringLiteral("[{timestamp}][{char_name}][IC][{area}({ipid})][{client_id}]{message}")},
        {"ooc", QStringLiteral("[{timestamp}][{char_name}][OOC][{area}({ipid})][{client_id}]{message}")},
        {"music", QStringLiteral("[{timestamp}][{char_name}][MUSIC][{ooc_name}({ipid})][{area}]{message}")},
        {"login", QStringLiteral("[{timestamp}][LOGIN][{success}][{ipid}][{char_name}({ooc_name})]")},
        {"cmd", QStringLiteral("[{timestamp}][{area}][CMD][{ipid}][{char_name}({ooc_name})]/{message} {args}")},
        {"kick", QStringLiteral("[{timestamp}][{moderator}][KICK][{target_ipid}]: {message}")},
        {"ban", QStringLiteral("[{timestamp}][{moderator}][BAN][{target_ipid}][{duration}]: {message}")},
        {"modcall", QStringLiteral("[{timestamp}][{area}][MODCALL][{ipid}][{client_id}][{char_name}({ooc_name})]: {message}")},
        {"connect", QStringLiteral("[{timestamp}][CONNECT][{ipid}][{target_ipid}][{hwid}]")},
    };
    return s_templates;
}

// A template is legacy-positional if it uses any %N field, not just %1 -
// an operator may well have dropped the leading timestamp field.
static bool isPositionalTemplate(const QString &f_tmpl)
{
    static const QRegularExpression s_positional(QStringLiteral("%[1-9]"));
    return f_tmpl.contains(s_positional);
}

// Everything a template can ask for; anything else in a template lands in the
// log line as written, so loading warns about unknown names.
static const QStringList &knownPlaceholders()
{
    static const QStringList s_placeholders = [] {
        QStringList l_names = LogEntry(LogEvent{}).values.keys();
        l_names.sort();
        return QStringList{QStringLiteral("timestamp")} + l_names;
    }();
    return s_placeholders;
}

// Two positional lineages exist in migrated configs: the 1.x logtext.ini
// layout (its comments document the field meanings) and the later sample
// layout that added client ids. The highest positional a template uses
// picks the lineage. The login layout is identical in both, and its %2
// always meant the login outcome.
struct PositionalLineage
{
    int field_count;
    QStringList fields;
};

static const QHash<QString, QList<PositionalLineage>> &positionalMigration()
{
    static const QHash<QString, QList<PositionalLineage>> s_migration = {
        {"ic", {{6, {"{timestamp}", "{char_name}", "{ooc_name}", "{ipid}", "{area}", "{message}"}}, {7, {"{timestamp}", "{area}", "{ipid}", "{client_id}", "{char_name}", "{ooc_name}", "{message}"}}}},
        {"ooc", {{6, {"{timestamp}", "{char_name}", "{ooc_name}", "{ipid}", "{area}", "{message}"}}, {7, {"{timestamp}", "{area}", "{ipid}", "{client_id}", "{char_name}", "{ooc_name}", "{message}"}}}},
        {"music", {{6, {"{timestamp}", "{char_name}", "{ooc_name}", "{ipid}", "{area}", "{message}"}}}},
        {"login", {{5, {"{timestamp}", "{success}", "{ipid}", "{char_name}", "{ooc_name}"}}}},
        {"cmd", {{7, {"{timestamp}", "{area}", "{char_name}", "{ooc_name}", "{message}", "{args}", "{ipid}"}}}},
        {"kick", {{4, {"{timestamp}", "{moderator}", "{target_ipid}", "{message}"}}}},
        {"ban", {{5, {"{timestamp}", "{moderator}", "{target_ipid}", "{duration}", "{message}"}}}},
        {"modcall", {{5, {"{timestamp}", "{area}", "{char_name}", "{ooc_name}", "{ipid}"}}, {6, {"{timestamp}", "{area}", "{ipid}", "{client_id}", "{char_name}", "{ooc_name}"}}}},
        {"connect", {{4, {"{timestamp}", "{ipid}", "{target_ipid}", "{hwid}"}}}},
    };
    return s_migration;
}

static QString migratePositionalTemplate(const QString &f_key, const QString &f_tmpl)
{
    auto l_it = positionalMigration().constFind(f_key);
    if (l_it == positionalMigration().constEnd()) {
        return f_tmpl;
    }

    int l_highest = 0;
    for (int i = 9; i >= 1; --i) {
        if (f_tmpl.contains(QStringLiteral("%") + QString::number(i))) {
            l_highest = i;
            break;
        }
    }

    const QStringList *l_fields = nullptr;
    for (const PositionalLineage &l_lineage : l_it.value()) {
        if (l_highest <= l_lineage.field_count) {
            l_fields = &l_lineage.fields;
            break;
        }
    }
    if (!l_fields) {
        qCWarning(akashiLog).noquote() << "logtext: template" << f_key << "uses %" + QString::number(l_highest)
                                       << "- beyond every known legacy layout, left as written.";
        return f_tmpl;
    }

    QString l_result = f_tmpl;
    for (int i = l_fields->size(); i >= 1; --i) {
        l_result.replace(QStringLiteral("%") + QString::number(i), l_fields->at(i - 1));
    }
    return l_result;
}

static void warnUnknownPlaceholders(const QString &f_key, const QString &f_tmpl)
{
    static const QRegularExpression s_token(QStringLiteral("\\{([a-z_]+)\\}"));
    auto l_matches = s_token.globalMatch(f_tmpl);
    while (l_matches.hasNext()) {
        const QString l_token = l_matches.next().captured(1);
        if (!knownPlaceholders().contains(l_token)) {
            qCWarning(akashiLog).noquote() << "logtext: template" << f_key << "uses unknown placeholder {" + l_token + "}"
                                           << "- it will appear in log lines as written. Known placeholders:"
                                           << knownPlaceholders().join(QStringLiteral(", "));
        }
    }

    // Fork configs write angle-bracket placeholder names; akashi does not
    // migrate foreign dialects, but it names them instead of failing silently.
    static const QRegularExpression s_angle_token(QStringLiteral("<([a-z_]+)>"));
    auto l_angle_matches = s_angle_token.globalMatch(f_tmpl);
    while (l_angle_matches.hasNext()) {
        const QString l_token = l_angle_matches.next().captured(1);
        qCWarning(akashiLog).noquote() << "logtext: template" << f_key << "uses unknown placeholder <" + l_token + ">"
                                       << "- it will appear in log lines as written. Known placeholders:"
                                       << knownPlaceholders().join(QStringLiteral(", "));
    }
}

LogService::LogService(ConfigStore *f_config_store, int f_remembered, QObject *parent) :
    Log(f_remembered, parent),
    m_config_store(f_config_store)
{
    reloadTemplates();
}

QString LogService::serviceId() const
{
    return QStringLiteral("akashi.log");
}

ServiceVersion LogService::serviceVersion() const
{
    return {1, 0, 0};
}

void LogService::setTemplate(const QString &f_type, const QString &f_template, const QString &f_owner_id)
{
    QString l_template = isPositionalTemplate(f_template) ? migratePositionalTemplate(f_type, f_template) : f_template;
    // Earlier samples, which nobody changed, are without the reason of a
    // modcall.
    static const QStringList s_without_reason = {
        QStringLiteral("[{timestamp}][{area}][MODCALL][{ipid}][{client_id}][{char_name}({ooc_name})]"),
        QStringLiteral("[{timestamp}][{area}][MODCALL][{ipid}][{char_name}({ooc_name})]"),
    };
    if (f_type == log_type::Modcall && s_without_reason.contains(l_template)) {
        l_template += QStringLiteral(": {message}");
    }
    warnUnknownPlaceholders(f_type, l_template);
    Log::setTemplate(f_type, l_template, f_owner_id);
}

void LogService::reloadTemplates()
{
    QSettings *l_settings = m_config_store ? m_config_store->settings(QStringLiteral("text/logtext")) : nullptr;
    for (auto l_it = defaultTemplates().constBegin(); l_it != defaultTemplates().constEnd(); ++l_it) {
        const QString l_own = l_settings ? l_settings->value(QStringLiteral("LogConfiguration/") + l_it.key()).toString() : QString();
        setTemplate(l_it.key(), l_own.isEmpty() ? l_it.value() : l_own);
    }
}

} // namespace akashi
