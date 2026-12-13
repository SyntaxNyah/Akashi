// AI-generated: written by Claude.
#include "akashi/script_functions.h"

#include "akashi/command_context.h"
#include "akashi/logging_categories.h"
#include "akashi/permissions.h"
#include "akashi/server_plugin_context.h"
#include "akashi/sanctions.h"
#include "core/server_context.h"

#include <QHash>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRecord>

#include <utility>
#include <vector>

// The C functions of script_functions.h. Each one only translates between C
// and ServerPluginContext or CommandContext, which hold all the checks.

struct AkashiFilterResult
{
    std::optional<QString> text;
};

struct AkashiRuleResult
{
    std::optional<QString> reason;
};

struct AkashiPacketResult
{
    std::optional<QStringList> fields;
};

using akashi::CommandContext;
using akashi::ServerPluginContext;

static ServerPluginContext *pluginOf(AkashiPlugin *f_plugin)
{
    // Scripts of this server always run with its own kind of context.
    return static_cast<ServerPluginContext *>(reinterpret_cast<akashi::PluginContext *>(f_plugin));
}

static CommandContext *commandOf(AkashiCommandContext *f_context)
{
    return reinterpret_cast<CommandContext *>(f_context);
}

static QString toString(const char *f_text, size_t f_length)
{
    return f_text ? QString::fromUtf8(f_text, qsizetype(f_length)) : QString();
}

// Returned text stays in here until the next call.
static const char *giveBytes(const QByteArray &f_bytes, size_t *f_out_length)
{
    static QByteArray s_last;
    s_last = f_bytes;
    if (f_out_length) {
        *f_out_length = size_t(s_last.size());
    }
    return s_last.constData();
}

static const char *giveText(const QString &f_text, size_t *f_out_length)
{
    return giveBytes(f_text.toUtf8(), f_out_length);
}

namespace {

// Text as C arrays, alive as long as this object.
class CTexts
{
  public:
    explicit CTexts(const QStringList &f_texts)
    {
        for (const QString &l_text : f_texts) {
            m_texts.push_back(l_text.toUtf8());
        }
        for (const QByteArray &l_text : m_texts) {
            m_pointers.push_back(l_text.constData());
            m_lengths.push_back(size_t(l_text.size()));
        }
    }

    int count() const { return int(m_pointers.size()); }
    const char *const *texts() const { return m_pointers.data(); }
    const size_t *lengths() const { return m_lengths.data(); }

  private:
    std::vector<QByteArray> m_texts;
    std::vector<const char *> m_pointers;
    std::vector<size_t> m_lengths;
};

} // namespace

static QStringList valuesAsText(const QVariantMap &f_map)
{
    QStringList l_values;
    for (const QVariant &l_value : f_map) {
        l_values.append(l_value.toString());
    }
    return l_values;
}

void akashi_filter_set_text(AkashiFilterResult *f_result, const char *f_text, size_t f_text_length)
{
    if (f_result) {
        f_result->text = toString(f_text, f_text_length);
    }
}

void akashi_rule_refuse(AkashiRuleResult *f_result, const char *f_reason, size_t f_reason_length)
{
    if (f_result) {
        f_result->reason = toString(f_reason, f_reason_length);
    }
}

void akashi_packet_set_fields(AkashiPacketResult *f_result, int f_field_count,
                              const char *const *f_fields, const size_t *f_field_lengths)
{
    if (!f_result) {
        return;
    }
    f_result->fields = QStringList();
    for (int i = 0; i < f_field_count; i++) {
        f_result->fields->append(toString(f_fields[i], f_field_lengths[i]));
    }
}

// --- Adding to the server ---

int akashi_register_command(AkashiPlugin *f_plugin, const char *f_name, size_t f_name_length,
                            const char *f_usage, size_t f_usage_length,
                            const char *f_description, size_t f_description_length,
                            AkashiCommandHandler f_handler, void *f_handler_data,
                            const char *f_permission, size_t f_permission_length, int f_min_args)
{
    akashi::CommandSpec l_spec;
    l_spec.name = toString(f_name, f_name_length);
    l_spec.usage = toString(f_usage, f_usage_length);
    l_spec.description = toString(f_description, f_description_length);
    l_spec.min_args = f_min_args;
    const QString l_permission = toString(f_permission, f_permission_length);
    if (!l_permission.isEmpty()) {
        l_spec.permissions = {l_permission};
    }
    if (l_spec.name.isEmpty() || !f_handler) {
        return 0;
    }
    return pluginOf(f_plugin)->addCommand(l_spec, [f_handler, f_handler_data](CommandContext &f_context) {
        const CTexts l_arguments(f_context.arguments());
        f_handler(f_handler_data, reinterpret_cast<AkashiCommandContext *>(&f_context),
                  l_arguments.count(), l_arguments.texts());
    });
}

int akashi_register_text_filter(AkashiPlugin *f_plugin, const char *f_id, size_t f_id_length,
                                int f_order, int f_always_active,
                                AkashiFilterHandler f_handler, void *f_handler_data)
{
    if (!f_handler) {
        return 0;
    }
    const auto l_filter = [f_handler, f_handler_data](const QString &f_text) -> std::optional<QString> {
        const QByteArray l_text = f_text.toUtf8();
        AkashiFilterResult l_result;
        if (!f_handler(f_handler_data, l_text.constData(), size_t(l_text.size()), &l_result)) {
            return std::nullopt;
        }
        return l_result.text.value_or(f_text);
    };
    return pluginOf(f_plugin)->addTextFilter(toString(f_id, f_id_length), f_order, akashi::TextFilterFn(l_filter), f_always_active != 0);
}

static void runRule(AkashiRuleHandler f_handler, void *f_data, const akashi::RuleContext &f_context,
                    const QVariantMap &f_arguments, AkashiRuleResult *f_result)
{
    const CTexts l_value_keys(f_context.payload.keys());
    const CTexts l_values(valuesAsText(f_context.payload));
    const CTexts l_argument_keys(f_arguments.keys());
    const CTexts l_arguments(valuesAsText(f_arguments));
    f_handler(f_data, f_context.player_state_id, f_context.area_id, f_context.floor_id,
              l_values.count(), l_value_keys.texts(), l_values.texts(),
              l_arguments.count(), l_argument_keys.texts(), l_arguments.texts(), f_result);
}

int akashi_register_rule_action(AkashiPlugin *f_plugin, const char *f_name, size_t f_name_length,
                                const char *f_phase, size_t f_phase_length,
                                AkashiRuleHandler f_handler, void *f_handler_data)
{
    const QString l_name = toString(f_name, f_name_length);
    const QString l_phase = toString(f_phase, f_phase_length);
    if (!f_handler) {
        return 0;
    }
    if (l_phase == QStringLiteral("after")) {
        return pluginOf(f_plugin)->addAfterAction(l_name, [f_handler, f_handler_data](akashi::ServiceRegistry &, const QVariantMap &f_arguments) -> akashi::AfterRuleFunction {
            return [f_handler, f_handler_data, f_arguments](const akashi::RuleContext &f_context) {
                runRule(f_handler, f_handler_data, f_context, f_arguments, nullptr);
            };
        });
    }
    if (l_phase != QStringLiteral("before")) {
        return 0;
    }
    return pluginOf(f_plugin)->addBeforeAction(l_name, [f_handler, f_handler_data](akashi::ServiceRegistry &, const QVariantMap &f_arguments) -> akashi::BeforeRuleFunction {
        return [f_handler, f_handler_data, f_arguments](const akashi::RuleContext &f_context) -> akashi::RuleVerdict {
            AkashiRuleResult l_result;
            runRule(f_handler, f_handler_data, f_context, f_arguments, &l_result);
            if (!l_result.reason) {
                return {true, {}};
            }
            return {false, l_result.reason->isEmpty() ? QStringLiteral("This is not allowed here.") : *l_result.reason};
        };
    });
}

int akashi_register_console_action(AkashiPlugin *f_plugin, const char *f_title, size_t f_title_length,
                                   AkashiTaskHandler f_handler, void *f_handler_data)
{
    if (!f_handler) {
        return 0;
    }
    return pluginOf(f_plugin)->addConsoleAction(toString(f_title, f_title_length), [f_handler, f_handler_data] { f_handler(f_handler_data); });
}

int akashi_register_permission(AkashiPlugin *f_plugin, const char *f_id, size_t f_id_length,
                               const char *f_display_name, size_t f_display_name_length,
                               const char *f_category, size_t f_category_length)
{
    akashi::PermissionInfo l_permission;
    l_permission.id = toString(f_id, f_id_length);
    l_permission.display_name = toString(f_display_name, f_display_name_length);
    l_permission.category = toString(f_category, f_category_length);
    return pluginOf(f_plugin)->addPermission(l_permission);
}

int akashi_register_outbound_interceptor(AkashiPlugin *f_plugin, const char *f_header, size_t f_header_length,
                                         int f_order, AkashiPacketHandler f_handler, void *f_handler_data)
{
    if (!f_handler) {
        return 0;
    }
    return pluginOf(f_plugin)->addPacketInterceptor(toString(f_header, f_header_length), f_order, [f_handler, f_handler_data](QString &f_header, QStringList &f_fields, int) {
        const QByteArray l_header = f_header.toUtf8();
        const CTexts l_fields(f_fields);
        AkashiPacketResult l_result;
        if (!f_handler(f_handler_data, l_header.constData(), size_t(l_header.size()),
                       l_fields.count(), l_fields.texts(), l_fields.lengths(), &l_result)) {
            return false;
        }
        if (l_result.fields) {
            f_fields = *l_result.fields;
        }
        return true;
    });
}

// --- Events ---

int akashi_subscribe_event(AkashiPlugin *f_plugin, const char *f_name, size_t f_name_length,
                           AkashiEventHandler f_handler, void *f_handler_data)
{
    if (!f_handler) {
        return 0;
    }
    // Scripts knew these events by other names first.
    static const QHash<QString, QString> s_old_names = {
        {QStringLiteral("player_joined_area"), QStringLiteral("player_joined")},
        {QStringLiteral("player_left_area"), QStringLiteral("player_left")},
        {QStringLiteral("ic_message"), QStringLiteral("ic_message_sent")},
        {QStringLiteral("ooc_message"), QStringLiteral("ooc_message_sent")},
    };
    QString l_name = toString(f_name, f_name_length);
    l_name = s_old_names.value(l_name, l_name);

    return pluginOf(f_plugin)->addObserver(l_name, 0, [f_handler, f_handler_data](const akashi::RuleContext &f_context) {
        // One flat map: the event's values and where it happened. The
        // event's own values win.
        QVariantMap l_values{
            {QStringLiteral("player_state_id"), f_context.player_state_id},
            {QStringLiteral("client_session_id"), f_context.client_session_id},
            {QStringLiteral("area_id"), f_context.area_id},
            {QStringLiteral("floor_id"), f_context.floor_id},
        };
        l_values.insert(f_context.payload);
        const CTexts l_keys(l_values.keys());
        const CTexts l_texts(valuesAsText(l_values));
        f_handler(f_handler_data, l_keys.count(), l_keys.texts(), l_texts.texts());
    });
}

int akashi_publish_event(AkashiPlugin *f_plugin, const char *f_name, size_t f_name_length,
                         int f_values_count, const char *const *f_values_keys, const char *const *f_values_values)
{
    QVariantMap l_values;
    for (int i = 0; i < f_values_count; i++) {
        l_values.insert(QString::fromUtf8(f_values_keys[i]), QString::fromUtf8(f_values_values[i]));
    }
    return pluginOf(f_plugin)->publishEvent(toString(f_name, f_name_length), l_values);
}

// --- Permissions ---

static std::optional<akashi::Audience> audienceFrom(const QString &f_audience, const QString &f_key)
{
    if (f_audience.toLower() == QStringLiteral("person")) {
        return akashi::Audience::person(f_key);
    }
    if (f_audience.toLower() == QStringLiteral("role")) {
        return akashi::Audience::role(f_key);
    }
    return std::nullopt;
}

int akashi_grant(AkashiPlugin *f_plugin, const char *f_permission, size_t f_permission_length,
                 const char *f_audience, size_t f_audience_length, const char *f_key, size_t f_key_length)
{
    const auto l_audience = audienceFrom(toString(f_audience, f_audience_length), toString(f_key, f_key_length));
    return l_audience && pluginOf(f_plugin)->addGrant(toString(f_permission, f_permission_length), *l_audience);
}

int akashi_revoke(AkashiPlugin *f_plugin, const char *f_permission, size_t f_permission_length,
                  const char *f_audience, size_t f_audience_length, const char *f_key, size_t f_key_length)
{
    const auto l_audience = audienceFrom(toString(f_audience, f_audience_length), toString(f_key, f_key_length));
    return l_audience && pluginOf(f_plugin)->removeGrant(toString(f_permission, f_permission_length), *l_audience);
}

// --- Log and console ---

void akashi_log(AkashiPlugin *, const char *f_text, size_t f_text_length)
{
    qCInfo(akashiScripting).noquote() << toString(f_text, f_text_length);
}

void akashi_console_print(AkashiPlugin *f_plugin, const char *f_text, size_t f_text_length)
{
    pluginOf(f_plugin)->printToConsole(toString(f_text, f_text_length));
}

// --- Settings ---

int akashi_config_declare(AkashiPlugin *f_plugin, const char *f_key, size_t f_key_length,
                          const char *f_type, size_t f_type_length,
                          const char *f_default_value, size_t f_default_value_length,
                          const char *f_description, size_t f_description_length)
{
    const QString l_type = toString(f_type, f_type_length).toLower();
    const QString l_text = toString(f_default_value, f_default_value_length);

    // A setting has the type of its default value.
    QVariant l_default = l_text;
    if (l_type == QStringLiteral("int")) {
        l_default = l_text.toInt();
    }
    else if (l_type == QStringLiteral("bool")) {
        l_default = l_text == QStringLiteral("true") || l_text == QStringLiteral("1");
    }
    else if (l_type == QStringLiteral("double")) {
        l_default = l_text.toDouble();
    }
    return pluginOf(f_plugin)->declareSettings({akashi::ConfigEntry(toString(f_key, f_key_length), l_default, toString(f_description, f_description_length))});
}

const char *akashi_config_get(AkashiPlugin *f_plugin, const char *f_key, size_t f_key_length,
                              const char *f_fallback, size_t f_fallback_length, size_t *f_out_length)
{
    const QVariant l_value = pluginOf(f_plugin)->setting(toString(f_key, f_key_length));
    return giveText(l_value.isValid() ? l_value.toString() : toString(f_fallback, f_fallback_length), f_out_length);
}

int akashi_config_set(AkashiPlugin *f_plugin, const char *f_key, size_t f_key_length,
                      const char *f_value, size_t f_value_length)
{
    return pluginOf(f_plugin)->setSetting(toString(f_key, f_key_length), toString(f_value, f_value_length));
}

// --- Files ---

const char *akashi_fs_read(AkashiPlugin *f_plugin, const char *f_path, size_t f_path_length, size_t *f_out_length)
{
    return giveBytes(pluginOf(f_plugin)->readFile(toString(f_path, f_path_length)), f_out_length);
}

int akashi_fs_write(AkashiPlugin *f_plugin, const char *f_path, size_t f_path_length,
                    const char *f_data, size_t f_data_length)
{
    return pluginOf(f_plugin)->writeFile(toString(f_path, f_path_length), QByteArray(f_data, qsizetype(f_data_length)));
}

int akashi_fs_exists(AkashiPlugin *f_plugin, const char *f_path, size_t f_path_length)
{
    return pluginOf(f_plugin)->fileExists(toString(f_path, f_path_length));
}

// --- Database ---

// The query with its values filled in, run. Empty when it failed.
static std::optional<QSqlQuery> runQuery(AkashiPlugin *f_plugin, const QSqlDatabase &f_database, const QString &f_sql,
                                         int f_param_count, const char *const *f_params, const size_t *f_param_lengths)
{
    if (!f_database.isOpen()) {
        return std::nullopt;
    }
    QSqlQuery l_query(f_database);
    l_query.prepare(f_sql);
    for (int i = 0; i < f_param_count; i++) {
        l_query.addBindValue(toString(f_params[i], f_param_lengths[i]));
    }
    if (!l_query.exec()) {
        qCWarning(akashiScripting).noquote() << "The SQL of" << pluginOf(f_plugin)->pluginId() << "failed:" << l_query.lastError().text();
        return std::nullopt;
    }
    return l_query;
}

static int readRows(std::optional<QSqlQuery> f_query, AkashiRowHandler f_handler, void *f_data)
{
    if (!f_query) {
        return -1;
    }
    int l_rows = 0;
    while (f_query->next()) {
        l_rows++;
        if (!f_handler) {
            continue;
        }
        const QSqlRecord l_record = f_query->record();
        QStringList l_names, l_values;
        for (int i = 0; i < l_record.count(); i++) {
            l_names.append(l_record.fieldName(i));
            l_values.append(l_record.value(i).toString());
        }
        const CTexts l_c_names(l_names);
        const CTexts l_c_values(l_values);
        f_handler(f_data, l_c_names.count(), l_c_names.texts(), l_c_values.texts());
    }
    return l_rows;
}

int akashi_sql_exec(AkashiPlugin *f_plugin, const char *f_sql, size_t f_sql_length,
                    int f_params_count, const char *const *f_params, const size_t *f_params_lengths)
{
    const auto l_query = runQuery(f_plugin, pluginOf(f_plugin)->database(), toString(f_sql, f_sql_length), f_params_count, f_params, f_params_lengths);
    return l_query ? l_query->numRowsAffected() : -1;
}

int akashi_sql_query(AkashiPlugin *f_plugin, const char *f_sql, size_t f_sql_length,
                     AkashiRowHandler f_row_handler, void *f_row_handler_data,
                     int f_params_count, const char *const *f_params, const size_t *f_params_lengths)
{
    return readRows(runQuery(f_plugin, pluginOf(f_plugin)->database(), toString(f_sql, f_sql_length), f_params_count, f_params, f_params_lengths),
                    f_row_handler, f_row_handler_data);
}

int akashi_sql_migrate(AkashiPlugin *f_plugin, int f_version, AkashiMigrationHandler f_handler, void *f_handler_data)
{
    // The handler reaches the same connection through akashi_sql_exec().
    return f_handler && pluginOf(f_plugin)->migrateDatabase(f_version, [f_handler, f_handler_data](QSqlDatabase &) {
        return f_handler(f_handler_data) != 0;
    });
}

int akashi_sql_read(AkashiPlugin *f_plugin, const char *f_source, size_t f_source_length,
                    const char *f_sql, size_t f_sql_length,
                    AkashiRowHandler f_row_handler, void *f_row_handler_data,
                    int f_params_count, const char *const *f_params, const size_t *f_params_lengths)
{
    return readRows(runQuery(f_plugin, pluginOf(f_plugin)->readDatabase(toString(f_source, f_source_length)), toString(f_sql, f_sql_length), f_params_count, f_params, f_params_lengths),
                    f_row_handler, f_row_handler_data);
}

// --- Scheduled jobs ---

int akashi_schedule_repeating(AkashiPlugin *f_plugin, const char *f_job_id, size_t f_job_id_length,
                              const char *f_day, size_t f_day_length, const char *f_time, size_t f_time_length,
                              AkashiTaskHandler f_handler, void *f_handler_data)
{
    const QTime l_time = QTime::fromString(toString(f_time, f_time_length), QStringLiteral("H:mm"));
    if (!l_time.isValid() || !f_handler) {
        return 0;
    }
    return pluginOf(f_plugin)->addJob(toString(f_job_id, f_job_id_length), akashi::Schedule::fromDayWord(toString(f_day, f_day_length), l_time),
                                      [f_handler, f_handler_data] { f_handler(f_handler_data); });
}

int akashi_schedule_once(AkashiPlugin *f_plugin, const char *f_job_id, size_t f_job_id_length,
                         const char *f_when, size_t f_when_length,
                         AkashiTaskHandler f_handler, void *f_handler_data)
{
    const auto l_when = akashi::parseWhen(toString(f_when, f_when_length), QDateTime::currentDateTime());
    if (!l_when || !f_handler) {
        return 0;
    }
    return pluginOf(f_plugin)->addJob(toString(f_job_id, f_job_id_length), akashi::Schedule::once(*l_when),
                                      [f_handler, f_handler_data] { f_handler(f_handler_data); });
}

void akashi_schedule_cancel(AkashiPlugin *f_plugin, const char *f_job_id, size_t f_job_id_length)
{
    pluginOf(f_plugin)->removeJob(toString(f_job_id, f_job_id_length));
}

const char *akashi_schedule_next_run(AkashiPlugin *f_plugin, const char *f_job_id, size_t f_job_id_length, size_t *f_out_length)
{
    const auto l_next = pluginOf(f_plugin)->nextRunAt(toString(f_job_id, f_job_id_length));
    return giveText(l_next ? l_next->toString(QStringLiteral("yyyy-MM-dd hh:mm")) : QString(), f_out_length);
}

// --- Areas and floors ---

const char *akashi_area_get(AkashiPlugin *f_plugin, int f_area_id, const char *f_key, size_t f_key_length, size_t *f_out_length)
{
    return giveText(pluginOf(f_plugin)->areaProperty(f_area_id, toString(f_key, f_key_length)).toString(), f_out_length);
}

int akashi_area_set(AkashiPlugin *f_plugin, int f_area_id, const char *f_key, size_t f_key_length,
                    const char *f_value, size_t f_value_length)
{
    return pluginOf(f_plugin)->setAreaProperty(f_area_id, toString(f_key, f_key_length), toString(f_value, f_value_length));
}

const char *akashi_floor_get(AkashiPlugin *f_plugin, int f_floor_id, const char *f_key, size_t f_key_length, size_t *f_out_length)
{
    const bool l_is_name = toString(f_key, f_key_length) == QStringLiteral("name");
    return giveText(l_is_name ? pluginOf(f_plugin)->floorName(f_floor_id) : QString(), f_out_length);
}

int akashi_world_area_count(AkashiPlugin *f_plugin)
{
    return pluginOf(f_plugin)->areaCount();
}

int akashi_world_floor_count(AkashiPlugin *f_plugin)
{
    return pluginOf(f_plugin)->floorCount();
}

// --- Discord ---

// The message each plugin is working on, by plugin id. Starting a new one
// replaces it, so one that was never sent does no harm.
static akashi::DiscordMessage &discordDraft(AkashiPlugin *f_plugin)
{
    static QHash<QString, akashi::DiscordMessage> s_drafts;
    return s_drafts[pluginOf(f_plugin)->pluginId()];
}

void akashi_discord_begin(AkashiPlugin *f_plugin)
{
    discordDraft(f_plugin) = akashi::DiscordMessage();
}

void akashi_discord_set(AkashiPlugin *f_plugin, const char *f_key, size_t f_key_length, const char *f_value, size_t f_value_length)
{
    akashi::DiscordMessage &l_message = discordDraft(f_plugin);
    const QString l_key = toString(f_key, f_key_length);
    const QString l_value = toString(f_value, f_value_length);
    if (l_key == QStringLiteral("content")) {
        l_message.setContent(l_value);
    }
    else if (l_key == QStringLiteral("username")) {
        l_message.setUsername(l_value);
    }
    else if (l_key == QStringLiteral("avatar_url")) {
        l_message.setAvatarUrl(l_value);
    }
    else if (l_key == QStringLiteral("tts")) {
        l_message.setTts(l_value == QStringLiteral("true") || l_value == QStringLiteral("1"));
    }
}

void akashi_discord_embed_begin(AkashiPlugin *f_plugin)
{
    discordDraft(f_plugin).beginEmbed();
}

void akashi_discord_embed_set(AkashiPlugin *f_plugin, const char *f_key, size_t f_key_length, const char *f_value, size_t f_value_length)
{
    akashi::DiscordMessage &l_message = discordDraft(f_plugin);
    const QString l_key = toString(f_key, f_key_length);
    const QString l_value = toString(f_value, f_value_length);
    if (l_key == QStringLiteral("title")) {
        l_message.setEmbedTitle(l_value);
    }
    else if (l_key == QStringLiteral("description")) {
        l_message.setEmbedDescription(l_value);
    }
    else if (l_key == QStringLiteral("url")) {
        l_message.setEmbedUrl(l_value);
    }
    else if (l_key == QStringLiteral("color")) {
        l_message.setEmbedColor(l_value);
    }
    else if (l_key == QStringLiteral("timestamp")) {
        l_message.setEmbedTimestamp(l_value);
    }
    else if (l_key == QStringLiteral("image")) {
        l_message.setEmbedImage(l_value);
    }
    else if (l_key == QStringLiteral("thumbnail")) {
        l_message.setEmbedThumbnail(l_value);
    }
}

void akashi_discord_embed_footer(AkashiPlugin *f_plugin, const char *f_text, size_t f_text_length,
                                 const char *f_icon_url, size_t f_icon_url_length)
{
    discordDraft(f_plugin).setEmbedFooter(toString(f_text, f_text_length), toString(f_icon_url, f_icon_url_length));
}

void akashi_discord_embed_author(AkashiPlugin *f_plugin, const char *f_name, size_t f_name_length,
                                 const char *f_url, size_t f_url_length, const char *f_icon_url, size_t f_icon_url_length)
{
    discordDraft(f_plugin).setEmbedAuthor(toString(f_name, f_name_length), toString(f_url, f_url_length), toString(f_icon_url, f_icon_url_length));
}

void akashi_discord_embed_field(AkashiPlugin *f_plugin, const char *f_name, size_t f_name_length,
                                const char *f_value, size_t f_value_length, int f_is_inline)
{
    discordDraft(f_plugin).addEmbedField(toString(f_name, f_name_length), toString(f_value, f_value_length), f_is_inline != 0);
}

void akashi_discord_embed_end(AkashiPlugin *f_plugin)
{
    discordDraft(f_plugin).endEmbed();
}

int akashi_discord_post(AkashiPlugin *f_plugin, const char *f_url, size_t f_url_length)
{
    akashi::DiscordMessage l_message = std::exchange(discordDraft(f_plugin), akashi::DiscordMessage());
    l_message.setRequestUrl(toString(f_url, f_url_length));
    return pluginOf(f_plugin)->postToDiscord(l_message);
}

// --- Inside a command handler ---

void akashi_reply(AkashiCommandContext *f_context, const char *f_text, size_t f_text_length)
{
    commandOf(f_context)->reply(toString(f_text, f_text_length));
}

void akashi_reply_to_area(AkashiCommandContext *f_context, const char *f_text, size_t f_text_length)
{
    commandOf(f_context)->replyToArea(toString(f_text, f_text_length));
}

int akashi_client_id(AkashiCommandContext *f_context)
{
    return commandOf(f_context)->clientId();
}

int akashi_area_id(AkashiCommandContext *f_context)
{
    return commandOf(f_context)->areaId();
}

const char *akashi_player_name(AkashiCommandContext *f_context, size_t *f_out_length)
{
    return giveText(commandOf(f_context)->name(), f_out_length);
}

const char *akashi_character(AkashiCommandContext *f_context, size_t *f_out_length)
{
    return giveText(commandOf(f_context)->character(), f_out_length);
}

const char *akashi_area_name(AkashiCommandContext *f_context, size_t *f_out_length)
{
    return giveText(commandOf(f_context)->areaName(), f_out_length);
}

int akashi_is_authenticated(AkashiCommandContext *f_context)
{
    return commandOf(f_context)->isAuthenticated();
}

int akashi_can_perform(AkashiCommandContext *f_context, const char *f_permission, size_t f_permission_length)
{
    return commandOf(f_context)->canPerform(toString(f_permission, f_permission_length));
}

int akashi_target_id(AkashiCommandContext *f_context, int f_argument)
{
    const auto l_target = commandOf(f_context)->resolveTarget(f_argument);
    return l_target ? l_target->clientId() : -1;
}

int akashi_target_reply(AkashiCommandContext *f_context, int f_argument, const char *f_text, size_t f_text_length)
{
    auto l_target = commandOf(f_context)->resolveTarget(f_argument);
    if (!l_target) {
        return 0;
    }
    l_target->reply(toString(f_text, f_text_length));
    return 1;
}

int akashi_target_has_sanction(AkashiCommandContext *f_context, int f_argument, const char *f_sanction_id, size_t f_sanction_id_length)
{
    const auto l_target = commandOf(f_context)->resolveTarget(f_argument);
    return l_target && l_target->hasSanction(toString(f_sanction_id, f_sanction_id_length));
}

// A script acts as whoever ran its command, so it cannot hand them powers
// they lack: the server's own sanctions and moves need the permission the
// server's own commands ask for. A sanction the script brought itself is up
// to the permission on the script's command.

int akashi_target_set_sanction(AkashiCommandContext *f_context, int f_argument,
                               const char *f_sanction_id, size_t f_sanction_id_length, int f_active)
{
    namespace permission = akashi::permission;
    static const QHash<QString, QString> s_needed = {
        {akashi::sanction::muted, permission::sanction_mute},
        {akashi::sanction::ooc_muted, permission::sanction_ooc_mute},
        {akashi::sanction::dj_blocked, permission::sanction_block_dj},
        {akashi::sanction::wtce_blocked, permission::sanction_block_wtce},
        {akashi::sanction::gimped, permission::sanction_gimp},
        {akashi::sanction::disemvoweled, permission::sanction_disemvowel},
        {akashi::sanction::shaken, permission::sanction_shake},
        {akashi::sanction::medieval, permission::sanction_medieval},
        {akashi::sanction::charcurse, permission::sanction_charcurse},
    };
    CommandContext *l_context = commandOf(f_context);
    auto l_target = l_context->resolveTarget(f_argument);
    if (!l_target) {
        return 0;
    }
    const QString l_sanction = toString(f_sanction_id, f_sanction_id_length);
    const QString l_needed = s_needed.value(l_sanction);
    if (!l_needed.isEmpty() && !l_context->canPerform(l_needed)) {
        l_context->reply(QStringLiteral("You need the permission %1 for that.").arg(l_needed));
        return 0;
    }
    if (f_active && l_target->canPerform(permission::sanction_immune) && !l_context->canPerform(permission::super)) {
        l_context->reply(QStringLiteral("That player is protected from sanctions."));
        return 0;
    }
    l_target->setSanction(l_sanction, f_active != 0);
    return 1;
}

int akashi_target_change_area(AkashiCommandContext *f_context, int f_argument, int f_area_id)
{
    namespace permission = akashi::permission;
    CommandContext *l_context = commandOf(f_context);
    auto l_target = l_context->resolveTarget(f_argument);
    if (!l_target || !l_context->server()->areaById(f_area_id)) {
        return 0;
    }
    if (l_target->clientId() != l_context->clientId()) {
        // As /area_kick has it: the first area is open to whoever runs this
        // one, any other takes a moderator, and a CM cannot be moved.
        const bool l_allowed = f_area_id == 0 ? l_context->canPerform(permission::cm_kick)
                                              : l_context->canPerform(permission::area_cm) && l_context->canPerform(permission::kick);
        if (!l_allowed) {
            l_context->reply(QStringLiteral("You need the permissions of /area_kick for that."));
            return 0;
        }
        if (l_target->canPerform(permission::area_cm)) {
            l_context->reply(QStringLiteral("You cannot move another CM."));
            return 0;
        }
    }
    l_target->changeArea(f_area_id);
    return 1;
}
