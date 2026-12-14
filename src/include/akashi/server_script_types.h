/* AI-generated: written by Claude. */
/* What the functions in server_script_functions.h work with, besides what
 * script_types.h has. */
#pragma once

#include "akashi/script_types.h"
#include "akashi_core_export.h"

#ifdef __cplusplus
extern "C"
{
#endif

    /* Return 0 to drop the message. To change it, call
     * akashi_filter_set_text() on f_result and return 1. */
    typedef struct AkashiFilterResult AkashiFilterResult;
    typedef int (*AkashiFilterHandler)(void *f_data, const char *f_text, size_t f_text_length,
                                       AkashiFilterResult *f_result);

    typedef void (*AkashiEventHandler)(void *f_data, int f_count,
                                       const char *const *f_keys, const char *const *f_values);

    /* Gets who does something and the values of it, and for an area rule the
     * settings it was attached with; f_settings_keys is null for others. To
     * refuse it, call akashi_action_refuse() in a "check", and to change it
     * akashi_action_set_values() in a "change". f_result is null for "done". */
    typedef struct AkashiActionResult AkashiActionResult;
    typedef void (*AkashiActionHandler)(void *f_data,
                                        int f_value_count, const char *const *f_value_keys, const char *const *f_values,
                                        int f_settings_count, const char *const *f_settings_keys, const char *const *f_settings,
                                        AkashiActionResult *f_result);

    /* A console task or a scheduled job. */
    typedef void (*AkashiTaskHandler)(void *f_data);

    /* Return 0 to drop the packet. To change it, call
     * akashi_packet_set_fields() on f_result and return 1. */
    typedef struct AkashiPacketResult AkashiPacketResult;
    typedef int (*AkashiPacketHandler)(void *f_data, const char *f_header, size_t f_header_length,
                                       int f_field_count, const char *const *f_fields, const size_t *f_field_lengths,
                                       AkashiPacketResult *f_result);

    /* One row of a query. */
    typedef void (*AkashiRowHandler)(void *f_data, int f_count,
                                     const char *const *f_columns, const char *const *f_values);

    /* Return 1 when the database is up to date, 0 to undo the changes. */
    typedef int (*AkashiMigrationHandler)(void *f_data);

    AKASHI_CORE_EXPORT void akashi_filter_set_text(AkashiFilterResult *f_result, const char *f_text, size_t f_text_length);
    AKASHI_CORE_EXPORT void akashi_action_refuse(AkashiActionResult *f_result, const char *f_reason, size_t f_reason_length);
    AKASHI_CORE_EXPORT void akashi_action_set_values(AkashiActionResult *f_result, int f_count,
                                                     const char *const *f_keys, const char *const *f_values);
    AKASHI_CORE_EXPORT void akashi_packet_set_fields(AkashiPacketResult *f_result, int f_field_count,
                                                     const char *const *f_fields, const size_t *f_field_lengths);

#ifdef __cplusplus
}
#endif
