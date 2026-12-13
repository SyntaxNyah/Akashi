/* AI-generated: written by Claude. */
/* Written by tools/script-functions/generate.py; change functions.json instead. */
#pragma once

#include "akashi/script_types.h"

// clang-format off

#ifdef __cplusplus
extern "C" {
#endif

/* --- Adding to the server --- */

/* Adds a chat command. The handler gets the command context and the list
 * of arguments. Needs "commands". */
AKASHI_CORE_EXPORT int akashi_register_command(AkashiPlugin *f_plugin, const char *f_name, size_t f_name_length, const char *f_usage, size_t f_usage_length, const char *f_description, size_t f_description_length, AkashiCommandHandler f_handler, void *f_handler_data, const char *f_permission, size_t f_permission_length, int f_min_args);

/* Adds a filter for IC messages; a lower order runs earlier. The handler
 * returns the new text, false to drop the message, or nothing to keep it.
 * A filter that is not always active runs only for players with the
 * sanction of the same name. Needs "text-filters". */
AKASHI_CORE_EXPORT int akashi_register_text_filter(AkashiPlugin *f_plugin, const char *f_id, size_t f_id_length, int f_order, int f_always_active, AkashiFilterHandler f_handler, void *f_handler_data);

/* Adds an action area rules can name. A "before" action can refuse what is
 * about to happen by returning the reason, or false for a stock one. Needs
 * "rules". */
AKASHI_CORE_EXPORT int akashi_register_rule_action(AkashiPlugin *f_plugin, const char *f_name, size_t f_name_length, const char *f_phase, size_t f_phase_length, AkashiRuleHandler f_handler, void *f_handler_data);

/* Adds a task to the server's console menu. Needs "console". */
AKASHI_CORE_EXPORT int akashi_register_console_action(AkashiPlugin *f_plugin, const char *f_title, size_t f_title_length, AkashiTaskHandler f_handler, void *f_handler_data);

/* Adds a permission the server owner can hand out. Needs "permissions". */
AKASHI_CORE_EXPORT int akashi_register_permission(AkashiPlugin *f_plugin, const char *f_id, size_t f_id_length, const char *f_display_name, size_t f_display_name_length, const char *f_category, size_t f_category_length);

/* Sees packets with this header on their way out, or every packet without
 * one; a lower order runs earlier. The handler gets the header and the
 * list of fields, and returns a new list, false to drop the packet, or
 * nothing to keep it. Needs "packets". */
AKASHI_CORE_EXPORT int akashi_register_outbound_interceptor(AkashiPlugin *f_plugin, const char *f_header, size_t f_header_length, int f_order, AkashiPacketHandler f_handler, void *f_handler_data);

/* --- Events --- */

/* Calls the handler with the event's values whenever the event happens.
 * Needs "rules". */
AKASHI_CORE_EXPORT int akashi_subscribe_event(AkashiPlugin *f_plugin, const char *f_name, size_t f_name_length, AkashiEventHandler f_handler, void *f_handler_data);

/* Tells everyone who listens to this event that it happened. Values arrive
 * as text. Needs "rules". */
AKASHI_CORE_EXPORT int akashi_publish_event(AkashiPlugin *f_plugin, const char *f_name, size_t f_name_length, int f_values_count, const char *const *f_values_keys, const char *const *f_values_values);

/* --- Permissions --- */

/* Grants a permission until the plugin stops: to a "person" by IPID, or to
 * a "role" by its id. Needs "permissions". */
AKASHI_CORE_EXPORT int akashi_grant(AkashiPlugin *f_plugin, const char *f_permission, size_t f_permission_length, const char *f_audience, size_t f_audience_length, const char *f_key, size_t f_key_length);

/* Takes back exactly this grant, if this plugin gave it. Needs
 * "permissions". */
AKASHI_CORE_EXPORT int akashi_revoke(AkashiPlugin *f_plugin, const char *f_permission, size_t f_permission_length, const char *f_audience, size_t f_audience_length, const char *f_key, size_t f_key_length);

/* --- Log and console --- */

/* Writes one line to the server's own output. */
AKASHI_CORE_EXPORT void akashi_log(AkashiPlugin *f_plugin, const char *f_text, size_t f_text_length);

/* Prints to the operator who started the running console task. Needs
 * "console". */
AKASHI_CORE_EXPORT void akashi_console_print(AkashiPlugin *f_plugin, const char *f_text, size_t f_text_length);

/* --- Settings --- */

/* Declares a setting in the plugin's settings file. The type is string,
 * int, bool or double. */
AKASHI_CORE_EXPORT int akashi_config_declare(AkashiPlugin *f_plugin, const char *f_key, size_t f_key_length, const char *f_type, size_t f_type_length, const char *f_default_value, size_t f_default_value_length, const char *f_description, size_t f_description_length);

/* Reads a setting as text. The fallback is for a setting that is neither
 * declared nor in the file. */
AKASHI_CORE_EXPORT const char *akashi_config_get(AkashiPlugin *f_plugin, const char *f_key, size_t f_key_length, const char *f_fallback, size_t f_fallback_length, size_t *f_out_length);

/* Changes a setting and saves it. */
AKASHI_CORE_EXPORT int akashi_config_set(AkashiPlugin *f_plugin, const char *f_key, size_t f_key_length, const char *f_value, size_t f_value_length);

/* --- Files --- */

/* Reads a file from the plugin's own folder; empty when there is none. */
AKASHI_CORE_EXPORT const char *akashi_fs_read(AkashiPlugin *f_plugin, const char *f_path, size_t f_path_length, size_t *f_out_length);

/* Writes a file in the plugin's own folder. */
AKASHI_CORE_EXPORT int akashi_fs_write(AkashiPlugin *f_plugin, const char *f_path, size_t f_path_length, const char *f_data, size_t f_data_length);

/* Tells whether a file exists in the plugin's own folder. */
AKASHI_CORE_EXPORT int akashi_fs_exists(AkashiPlugin *f_plugin, const char *f_path, size_t f_path_length);

/* --- Database --- */

/* Runs a statement on the plugin's own database and returns how many rows
 * it changed, or -1 when it failed. */
AKASHI_CORE_EXPORT int akashi_sql_exec(AkashiPlugin *f_plugin, const char *f_sql, size_t f_sql_length, int f_params_count, const char *const *f_params, const size_t *f_params_lengths);

/* Calls the handler with every row a query on the plugin's own database
 * finds, and returns how many there were, or -1 when it failed. */
AKASHI_CORE_EXPORT int akashi_sql_query(AkashiPlugin *f_plugin, const char *f_sql, size_t f_sql_length, AkashiRowHandler f_row_handler, void *f_row_handler_data, int f_params_count, const char *const *f_params, const size_t *f_params_lengths);

/* Runs the handler when the plugin's database is older than this version.
 * The handler returns true when the database is up to date; otherwise its
 * changes are undone. */
AKASHI_CORE_EXPORT int akashi_sql_migrate(AkashiPlugin *f_plugin, int f_version, AkashiMigrationHandler f_handler, void *f_handler_data);

/* Like sql_query, but reads the server's database ("main") or the one of
 * another plugin, by its id. Needs "all-databases". */
AKASHI_CORE_EXPORT int akashi_sql_read(AkashiPlugin *f_plugin, const char *f_source, size_t f_source_length, const char *f_sql, size_t f_sql_length, AkashiRowHandler f_row_handler, void *f_row_handler_data, int f_params_count, const char *const *f_params, const size_t *f_params_lengths);

/* --- Scheduled jobs --- */

/* Runs the handler at a time like "18:30", every day with "daily" or on a
 * weekday by its name. Needs "scheduler". */
AKASHI_CORE_EXPORT int akashi_schedule_repeating(AkashiPlugin *f_plugin, const char *f_job_id, size_t f_job_id_length, const char *f_day, size_t f_day_length, const char *f_time, size_t f_time_length, AkashiTaskHandler f_handler, void *f_handler_data);

/* Runs the handler one time: after a duration like "1d12h", on a weekday,
 * or at a date like "01.01.2028 18:00". Needs "scheduler". */
AKASHI_CORE_EXPORT int akashi_schedule_once(AkashiPlugin *f_plugin, const char *f_job_id, size_t f_job_id_length, const char *f_when, size_t f_when_length, AkashiTaskHandler f_handler, void *f_handler_data);

/* Cancels a job of this plugin. Needs "scheduler". */
AKASHI_CORE_EXPORT void akashi_schedule_cancel(AkashiPlugin *f_plugin, const char *f_job_id, size_t f_job_id_length);

/* Tells when a job runs next, as "yyyy-MM-dd hh:mm"; empty when it does
 * not. Needs "scheduler". */
AKASHI_CORE_EXPORT const char *akashi_schedule_next_run(AkashiPlugin *f_plugin, const char *f_job_id, size_t f_job_id_length, size_t *f_out_length);

/* --- Areas and floors --- */

/* Reads an area property such as "name", "status" or "player_count". Needs
 * "world". */
AKASHI_CORE_EXPORT const char *akashi_area_get(AkashiPlugin *f_plugin, int f_area_id, const char *f_key, size_t f_key_length, size_t *f_out_length);

/* Changes an area property that can be changed. Needs "world". */
AKASHI_CORE_EXPORT int akashi_area_set(AkashiPlugin *f_plugin, int f_area_id, const char *f_key, size_t f_key_length, const char *f_value, size_t f_value_length);

/* Reads a floor property; the only one is "name". Needs "world". */
AKASHI_CORE_EXPORT const char *akashi_floor_get(AkashiPlugin *f_plugin, int f_floor_id, const char *f_key, size_t f_key_length, size_t *f_out_length);

/* The number of areas. Needs "world". */
AKASHI_CORE_EXPORT int akashi_world_area_count(AkashiPlugin *f_plugin);

/* The number of floors. Needs "world". */
AKASHI_CORE_EXPORT int akashi_world_floor_count(AkashiPlugin *f_plugin);

/* --- Discord --- */

/* Starts a message. A plugin works on one message at a time. Needs
 * "discord". */
AKASHI_CORE_EXPORT void akashi_discord_begin(AkashiPlugin *f_plugin);

/* Sets the message's content, username, avatar_url or tts. Needs
 * "discord". */
AKASHI_CORE_EXPORT void akashi_discord_set(AkashiPlugin *f_plugin, const char *f_key, size_t f_key_length, const char *f_value, size_t f_value_length);

/* Starts an embed in the message. Needs "discord". */
AKASHI_CORE_EXPORT void akashi_discord_embed_begin(AkashiPlugin *f_plugin);

/* Sets the embed's title, description, url, color, timestamp, image or
 * thumbnail. Needs "discord". */
AKASHI_CORE_EXPORT void akashi_discord_embed_set(AkashiPlugin *f_plugin, const char *f_key, size_t f_key_length, const char *f_value, size_t f_value_length);

/* Sets the embed's footer. Needs "discord". */
AKASHI_CORE_EXPORT void akashi_discord_embed_footer(AkashiPlugin *f_plugin, const char *f_text, size_t f_text_length, const char *f_icon_url, size_t f_icon_url_length);

/* Sets the embed's author. Needs "discord". */
AKASHI_CORE_EXPORT void akashi_discord_embed_author(AkashiPlugin *f_plugin, const char *f_name, size_t f_name_length, const char *f_url, size_t f_url_length, const char *f_icon_url, size_t f_icon_url_length);

/* Adds a field to the embed. Needs "discord". */
AKASHI_CORE_EXPORT void akashi_discord_embed_field(AkashiPlugin *f_plugin, const char *f_name, size_t f_name_length, const char *f_value, size_t f_value_length, int f_is_inline);

/* Finishes the embed. Needs "discord". */
AKASHI_CORE_EXPORT void akashi_discord_embed_end(AkashiPlugin *f_plugin);

/* Sends the message to a webhook. Needs "discord". */
AKASHI_CORE_EXPORT int akashi_discord_post(AkashiPlugin *f_plugin, const char *f_url, size_t f_url_length);

/* --- Inside a command handler --- */
/* These take the context the command handler got, and only work until that
 * handler returns. */

/* Answers whoever ran the command. */
AKASHI_CORE_EXPORT void akashi_reply(AkashiCommandContext *f_context, const char *f_text, size_t f_text_length);

/* Answers everyone in the area of whoever ran the command. */
AKASHI_CORE_EXPORT void akashi_reply_to_area(AkashiCommandContext *f_context, const char *f_text, size_t f_text_length);

/* The client id of whoever ran the command. */
AKASHI_CORE_EXPORT int akashi_client_id(AkashiCommandContext *f_context);

/* The area they are in. */
AKASHI_CORE_EXPORT int akashi_area_id(AkashiCommandContext *f_context);

/* Their OOC name. */
AKASHI_CORE_EXPORT const char *akashi_player_name(AkashiCommandContext *f_context, size_t *f_out_length);

/* Their character. */
AKASHI_CORE_EXPORT const char *akashi_character(AkashiCommandContext *f_context, size_t *f_out_length);

/* The name of the area they are in. */
AKASHI_CORE_EXPORT const char *akashi_area_name(AkashiCommandContext *f_context, size_t *f_out_length);

/* Whether they are logged in as a moderator. */
AKASHI_CORE_EXPORT int akashi_is_authenticated(AkashiCommandContext *f_context);

/* Whether they have a permission. */
AKASHI_CORE_EXPORT int akashi_can_perform(AkashiCommandContext *f_context, const char *f_permission, size_t f_permission_length);

/* The client id the given argument names, or -1 after telling them it
 * names nobody. */
AKASHI_CORE_EXPORT int akashi_target_id(AkashiCommandContext *f_context, int f_argument);

/* Sends text to the player the argument names. */
AKASHI_CORE_EXPORT int akashi_target_reply(AkashiCommandContext *f_context, int f_argument, const char *f_text, size_t f_text_length);

/* Whether the player the argument names has a sanction. */
AKASHI_CORE_EXPORT int akashi_target_has_sanction(AkashiCommandContext *f_context, int f_argument, const char *f_sanction_id, size_t f_sanction_id_length);

/* Sets or lifts a sanction. For one of the server's own sanctions, whoever
 * ran the command needs the permission its own command asks for. A
 * protected player can only be sanctioned by super. */
AKASHI_CORE_EXPORT int akashi_target_set_sanction(AkashiCommandContext *f_context, int f_argument, const char *f_sanction_id, size_t f_sanction_id_length, int f_active);

/* Moves the player the argument names to another area. Moving somebody
 * else needs the permissions of /area_kick. */
AKASHI_CORE_EXPORT int akashi_target_change_area(AkashiCommandContext *f_context, int f_argument, int f_area_id);

#ifdef __cplusplus
}
#endif
