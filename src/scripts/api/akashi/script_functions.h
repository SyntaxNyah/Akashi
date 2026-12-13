/* AI-generated: written by Claude. */
/* Written by src/scripts/generate.py; change the list of functions instead. */
#pragma once

#include "akashi/script_types.h"

// clang-format off

#ifdef __cplusplus
extern "C" {
#endif

/* --- Commands --- */

/* Adds a chat command. The handler gets the command context and the list
 * of arguments. Needs "commands". */
AKASHI_LIBRARY_EXPORT int akashi_register_command(AkashiPlugin *f_plugin, const char *f_name, size_t f_name_length, const char *f_usage, size_t f_usage_length, const char *f_description, size_t f_description_length, AkashiCommandHandler f_handler, void *f_handler_data, const char *f_permission, size_t f_permission_length, int f_min_args);

/* --- Log --- */

/* Writes one line to the program's own output. */
AKASHI_LIBRARY_EXPORT void akashi_log(AkashiPlugin *f_plugin, const char *f_text, size_t f_text_length);

/* --- Settings --- */

/* Declares a setting in the plugin's settings file. The type is string,
 * int, bool or double. */
AKASHI_LIBRARY_EXPORT int akashi_config_declare(AkashiPlugin *f_plugin, const char *f_key, size_t f_key_length, const char *f_type, size_t f_type_length, const char *f_default_value, size_t f_default_value_length, const char *f_description, size_t f_description_length);

/* Reads a setting as text. The fallback is for a setting that is neither
 * declared nor in the file. */
AKASHI_LIBRARY_EXPORT const char *akashi_config_get(AkashiPlugin *f_plugin, const char *f_key, size_t f_key_length, const char *f_fallback, size_t f_fallback_length, size_t *f_out_length);

/* Changes a setting and saves it. */
AKASHI_LIBRARY_EXPORT int akashi_config_set(AkashiPlugin *f_plugin, const char *f_key, size_t f_key_length, const char *f_value, size_t f_value_length);

/* --- Files --- */

/* Reads a file from the plugin's own folder; empty when there is none. */
AKASHI_LIBRARY_EXPORT const char *akashi_fs_read(AkashiPlugin *f_plugin, const char *f_path, size_t f_path_length, size_t *f_out_length);

/* Writes a file in the plugin's own folder. */
AKASHI_LIBRARY_EXPORT int akashi_fs_write(AkashiPlugin *f_plugin, const char *f_path, size_t f_path_length, const char *f_data, size_t f_data_length);

/* Tells whether a file exists in the plugin's own folder. */
AKASHI_LIBRARY_EXPORT int akashi_fs_exists(AkashiPlugin *f_plugin, const char *f_path, size_t f_path_length);

/* --- Inside a command handler --- */
/* These take the context the command handler got, and only work until that
 * handler returns. */

/* Answers whoever ran the command. */
AKASHI_LIBRARY_EXPORT void akashi_reply(AkashiCommandContext *f_context, const char *f_text, size_t f_text_length);

/* Whether whoever ran the command has a permission. */
AKASHI_LIBRARY_EXPORT int akashi_can_perform(AkashiCommandContext *f_context, const char *f_permission, size_t f_permission_length);

#ifdef __cplusplus
}
#endif
