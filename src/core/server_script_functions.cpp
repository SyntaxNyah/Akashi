// AI-generated: written by Claude.
#include "akashi/server_script_functions.h"

#include "akashi/command_context.h"
#include "akashi/database.h"
#include "akashi/logging_categories.h"
#include "akashi/permissions.h"
#include "akashi/sanctions.h"
#include "akashi/server_plugin_context.h"
#include "plugins/service_registry.h"
#include "scripts/script_text.h"
#include "world/world.h"

#include <QHash>

#include <functional>
#include <optional>
#include <utility>

// The C functions of server_script_functions.h. Each one only translates between C
// and ServerPluginContext or CommandContext, which hold all the checks.

struct AkashiFilterResult
{
    std::optional<QString> text;
};

struct AkashiActionResult
{
    std::optional<QString> reason;
    QVariantMap values;
};

struct AkashiPacketResult
{
    std::optional<QStringList> fields;
};

using akashi::CommandContext;
using akashi::CTexts;
using akashi::giveText;
using akashi::ServerPluginContext;
using akashi::toString;

static ServerPluginContext *pluginOf(AkashiPlugin *f_plugin)
{
    // Scripts of this server always run with its own kind of context.
    return static_cast<ServerPluginContext *>(reinterpret_cast<akashi::PluginContext *>(f_plugin));
}

static CommandContext *commandOf(AkashiCommandContext *f_context)
{
    return static_cast<CommandContext *>(reinterpret_cast<akashi::CommandCall *>(f_context));
}

static QStringList valuesAsText(const QVariantMap &f_map)
{
    QStringList l_values;
    for (const QVariant &l_value : f_map) {
        l_values.append(l_value.toString());
    }
    return l_values;
}

static QVariantMap toMap(int f_count, const char *const *f_keys, const char *const *f_values)
{
    QVariantMap l_map;
    for (int i = 0; i < f_count; i++) {
        l_map.insert(QString::fromUtf8(f_keys[i]), QString::fromUtf8(f_values[i]));
    }
    return l_map;
}

void akashi_filter_set_text(AkashiFilterResult *f_result, const char *f_text, size_t f_text_length)
{
    if (f_result) {
        f_result->text = toString(f_text, f_text_length);
    }
}

void akashi_action_refuse(AkashiActionResult *f_result, const char *f_reason, size_t f_reason_length)
{
    if (f_result) {
        f_result->reason = toString(f_reason, f_reason_length);
    }
}

void akashi_action_set_values(AkashiActionResult *f_result, int f_count, const char *const *f_keys, const char *const *f_values)
{
    if (f_result) {
        f_result->values = toMap(f_count, f_keys, f_values);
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

// One map of who does it, where, and the values. A value wins over what the
// player has under the same name.
static QVariantMap valuesOf(const akashi::ActionInfo &f_info)
{
    const akashi::Actor &l_actor = f_info.actor;
    QVariantMap l_values{
        {QStringLiteral("area_id"), f_info.area_id},
        {QStringLiteral("client_identity_id"), l_actor.client_identity_id},
        {QStringLiteral("client_session_id"), l_actor.client_session_id},
        {QStringLiteral("character_id"), l_actor.character_id},
        {QStringLiteral("char_name"), l_actor.character},
        {QStringLiteral("showname"), l_actor.showname},
        {QStringLiteral("ooc_name"), l_actor.ooc_name},
        {QStringLiteral("ipid"), l_actor.ipid},
    };
    l_values.insert(f_info.values);
    return l_values;
}

// The function of a script for one step of an action.
struct ScriptStep
{
    AkashiActionHandler handler;
    void *data;
    // Only an area rule has them.
    std::optional<QVariantMap> settings;

    void call(const akashi::ActionInfo &f_info, AkashiActionResult *f_result) const
    {
        const QVariantMap l_values = valuesOf(f_info);
        const QVariantMap l_settings = settings.value_or(QVariantMap());
        const CTexts l_value_keys(l_values.keys());
        const CTexts l_value_texts(valuesAsText(l_values));
        const CTexts l_settings_keys(l_settings.keys());
        const CTexts l_settings_texts(valuesAsText(l_settings));
        // An empty list has no address, but a rule without settings is one too.
        static const char *const s_none[] = {nullptr};
        const char *const *l_keys = l_settings.isEmpty() ? s_none : l_settings_keys.texts();
        handler(data, l_value_keys.count(), l_value_keys.texts(), l_value_texts.texts(),
                l_settings_keys.count(), settings ? l_keys : nullptr, l_settings_texts.texts(), f_result);
    }

    void change(const akashi::ActionInfo &f_info, QVariantMap &f_values) const
    {
        AkashiActionResult l_result;
        call(f_info, &l_result);
        f_values.insert(l_result.values);
    }
    akashi::Refusal check(const akashi::ActionInfo &f_info) const
    {
        AkashiActionResult l_result;
        call(f_info, &l_result);
        return l_result.reason && l_result.reason->isEmpty() ? QStringLiteral("This is not allowed here.") : l_result.reason;
    }
    void done(const akashi::ActionInfo &f_info) const { call(f_info, nullptr); }
};

int akashi_register_rule(AkashiPlugin *f_plugin, const char *f_name, size_t f_name_length,
                         const char *f_step, size_t f_step_length,
                         AkashiActionHandler f_handler, void *f_handler_data)
{
    const QString l_name = toString(f_name, f_name_length);
    const QString l_step = toString(f_step, f_step_length);
    akashi::ServerPluginContext *l_plugin = pluginOf(f_plugin);
    const auto l_with = [f_handler, f_handler_data](const QVariantMap &f_settings) { return ScriptStep{f_handler, f_handler_data, f_settings}; };
    if (!f_handler) {
        return 0;
    }
    if (l_step == QStringLiteral("change")) {
        return l_plugin->addChangeRule(l_name, [l_with](const QVariantMap &f_settings) { return std::bind_front(&ScriptStep::change, l_with(f_settings)); });
    }
    if (l_step == QStringLiteral("check")) {
        return l_plugin->addCheckRule(l_name, [l_with](const QVariantMap &f_settings) { return std::bind_front(&ScriptStep::check, l_with(f_settings)); });
    }
    if (l_step == QStringLiteral("done")) {
        return l_plugin->addDoneRule(l_name, [l_with](const QVariantMap &f_settings) { return std::bind_front(&ScriptStep::done, l_with(f_settings)); });
    }
    return 0;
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

// --- Actions ---

int akashi_register_action_hook(AkashiPlugin *f_plugin, const char *f_action, size_t f_action_length,
                                const char *f_step, size_t f_step_length,
                                AkashiActionHandler f_handler, void *f_handler_data, int f_order)
{
    const QString l_action = toString(f_action, f_action_length);
    const QString l_step = toString(f_step, f_step_length);
    akashi::ServerPluginContext *l_plugin = pluginOf(f_plugin);
    const ScriptStep l_function{f_handler, f_handler_data, std::nullopt};
    if (!f_handler) {
        return 0;
    }
    if (l_step == QStringLiteral("change")) {
        return l_plugin->addActionChange(l_action, f_order, std::bind_front(&ScriptStep::change, l_function));
    }
    if (l_step == QStringLiteral("check")) {
        return l_plugin->addActionCheck(l_action, f_order, std::bind_front(&ScriptStep::check, l_function));
    }
    if (l_step == QStringLiteral("done")) {
        return l_plugin->addActionDone(l_action, f_order, std::bind_front(&ScriptStep::done, l_function));
    }
    return 0;
}

// A refusal without words still has to look like one.
static const char *reasonOf(const akashi::Refusal &f_refusal, size_t *f_length)
{
    const bool l_is_silent = f_refusal && f_refusal->isEmpty();
    return giveText(l_is_silent ? QStringLiteral("This is not allowed here.") : f_refusal.value_or(QString()), f_length);
}

const char *akashi_perform_action(AkashiPlugin *f_plugin, const char *f_action, size_t f_action_length, int f_area_id,
                                  int f_values_count, const char *const *f_values_keys, const char *const *f_values_values, size_t *f_length)
{
    return reasonOf(pluginOf(f_plugin)->perform(toString(f_action, f_action_length), f_area_id, toMap(f_values_count, f_values_keys, f_values_values)), f_length);
}

const char *akashi_perform_action_for(AkashiPlugin *f_plugin, int f_client_identity_id, const char *f_action, size_t f_action_length,
                                      int f_values_count, const char *const *f_values_keys, const char *const *f_values_values, size_t *f_length)
{
    return reasonOf(pluginOf(f_plugin)->performFor(f_client_identity_id, toString(f_action, f_action_length), toMap(f_values_count, f_values_keys, f_values_values)), f_length);
}

// --- Events ---

int akashi_subscribe_event(AkashiPlugin *f_plugin, const char *f_name, size_t f_name_length,
                           AkashiEventHandler f_handler, void *f_handler_data)
{
    if (!f_handler) {
        return 0;
    }
    return pluginOf(f_plugin)->addObserver(toString(f_name, f_name_length), 0, [f_handler, f_handler_data](const akashi::ActionInfo &f_info) {
        const QVariantMap l_values = valuesOf(f_info);
        const CTexts l_keys(l_values.keys());
        const CTexts l_texts(valuesAsText(l_values));
        f_handler(f_handler_data, l_keys.count(), l_keys.texts(), l_texts.texts());
    });
}

int akashi_publish_event(AkashiPlugin *f_plugin, const char *f_name, size_t f_name_length,
                         int f_values_count, const char *const *f_values_keys, const char *const *f_values_values, int f_area_id)
{
    return pluginOf(f_plugin)->publishEvent(toString(f_name, f_name_length), toMap(f_values_count, f_values_keys, f_values_values), f_area_id);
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

// --- Console ---

void akashi_console_print(AkashiPlugin *f_plugin, const char *f_text, size_t f_text_length)
{
    pluginOf(f_plugin)->printToConsole(toString(f_text, f_text_length));
}

// --- Database ---

static QVariantList toValues(int f_count, const char *const *f_values, const size_t *f_lengths)
{
    QVariantList l_values;
    for (int i = 0; i < f_count; i++) {
        l_values.append(toString(f_values[i], f_lengths[i]));
    }
    return l_values;
}

// Says whose SQL failed, the rest is in the line before it.
static int sqlFailed(AkashiPlugin *f_plugin)
{
    qCWarning(akashiScripting).noquote() << "The SQL of" << pluginOf(f_plugin)->pluginId() << "failed.";
    return -1;
}

// Gives every row to the handler and returns how many there were.
static int readRows(AkashiPlugin *f_plugin, const akashi::Database &f_database, const QString &f_sql, const QVariantList &f_values, AkashiRowHandler f_handler, void *f_data)
{
    if (!f_database.isOpen()) {
        return -1;
    }
    int l_rows = 0;
    const bool l_worked = f_database.readEach(f_sql, f_values, [&](const akashi::DatabaseRow &f_row) {
        l_rows++;
        if (!f_handler) {
            return;
        }
        QStringList l_values;
        for (const QVariant &l_value : f_row.values()) {
            l_values.append(l_value.toString());
        }
        const CTexts l_c_names(f_row.names());
        const CTexts l_c_values(l_values);
        f_handler(f_data, l_c_names.count(), l_c_names.texts(), l_c_values.texts());
    });
    return l_worked ? l_rows : sqlFailed(f_plugin);
}

int akashi_sql_exec(AkashiPlugin *f_plugin, const char *f_sql, size_t f_sql_length,
                    int f_params_count, const char *const *f_params, const size_t *f_params_lengths)
{
    const akashi::Database l_database = pluginOf(f_plugin)->database();
    if (!l_database.isOpen()) {
        return -1;
    }
    const auto l_change = l_database.change(toString(f_sql, f_sql_length), toValues(f_params_count, f_params, f_params_lengths));
    return l_change ? l_change->rows : sqlFailed(f_plugin);
}

int akashi_sql_query(AkashiPlugin *f_plugin, const char *f_sql, size_t f_sql_length,
                     AkashiRowHandler f_row_handler, void *f_row_handler_data,
                     int f_params_count, const char *const *f_params, const size_t *f_params_lengths)
{
    return readRows(f_plugin, pluginOf(f_plugin)->database(), toString(f_sql, f_sql_length), toValues(f_params_count, f_params, f_params_lengths),
                    f_row_handler, f_row_handler_data);
}

int akashi_sql_migrate(AkashiPlugin *f_plugin, int f_version, AkashiMigrationHandler f_handler, void *f_handler_data)
{
    // The handler reaches the same connection through akashi_sql_exec().
    return f_handler && pluginOf(f_plugin)->migrateDatabase(f_version, [f_handler, f_handler_data](const akashi::Database &) {
        return f_handler(f_handler_data) != 0;
    });
}

int akashi_sql_read(AkashiPlugin *f_plugin, const char *f_source, size_t f_source_length,
                    const char *f_sql, size_t f_sql_length,
                    AkashiRowHandler f_row_handler, void *f_row_handler_data,
                    int f_params_count, const char *const *f_params, const size_t *f_params_lengths)
{
    return readRows(f_plugin, pluginOf(f_plugin)->readDatabase(toString(f_source, f_source_length)), toString(f_sql, f_sql_length), toValues(f_params_count, f_params, f_params_lengths),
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

void akashi_reply_to_area(AkashiCommandContext *f_context, const char *f_text, size_t f_text_length)
{
    commandOf(f_context)->replyToArea(toString(f_text, f_text_length));
}

int akashi_client_identity_id(AkashiCommandContext *f_context)
{
    return commandOf(f_context)->identityId();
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

int akashi_target_id(AkashiCommandContext *f_context, int f_argument)
{
    const auto l_target = commandOf(f_context)->resolveTarget(f_argument);
    return l_target ? l_target->identityId() : -1;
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
    if (!l_target || !l_context->services()->resolve<akashi::World>(QStringLiteral("akashi.world"))->areaById(f_area_id)) {
        return 0;
    }
    if (l_target->identityId() != l_context->identityId()) {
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
    if (const akashi::Refusal l_refusal = l_target->changeArea(f_area_id)) {
        l_context->reply(*l_refusal);
        return 0;
    }
    return 1;
}
