/* AI-generated: written by Claude. */
/*
 * What the functions in script_functions.h work with. Plain C, so a script
 * host can be written in anything that can call C.
 *
 * Text is UTF-8, passed as a pointer and a length. Text the server returns
 * stays valid until the next call, so copy it right away. Everything runs on
 * the server's main thread.
 */
#pragma once

#include "akashi_core_export.h"

#include <stddef.h>

#ifdef __cplusplus
namespace akashi {
class PluginContext;
}
extern "C"
{
#endif

    /* One running plugin. Every function acts for it, within the limits of
     * its "uses" list, and what it adds is removed when it stops. */
    typedef struct AkashiPlugin AkashiPlugin;

    /* Who ran a command and with what. Valid until the handler returns. */
    typedef struct AkashiCommandContext AkashiCommandContext;

    /* f_data is whatever was passed along with the handler. */

    typedef void (*AkashiCommandHandler)(void *f_data, AkashiCommandContext *f_context,
                                         int f_argument_count, const char *const *f_arguments);

    /* Return 0 to drop the message. To change it, call
     * akashi_filter_set_text() on f_result and return 1. */
    typedef struct AkashiFilterResult AkashiFilterResult;
    typedef int (*AkashiFilterHandler)(void *f_data, const char *f_text, size_t f_text_length,
                                       AkashiFilterResult *f_result);

    typedef void (*AkashiEventHandler)(void *f_data, int f_count,
                                       const char *const *f_keys, const char *const *f_values);

    /* Gets the event's values and the arguments the area rule was written
     * with. A "before" action refuses with akashi_rule_refuse(); f_result is
     * null for an "after" action. */
    typedef struct AkashiRuleResult AkashiRuleResult;
    typedef void (*AkashiRuleHandler)(void *f_data,
                                      int f_player_state_id, int f_area_id, int f_floor_id,
                                      int f_value_count, const char *const *f_value_keys, const char *const *f_values,
                                      int f_argument_count, const char *const *f_argument_keys, const char *const *f_arguments,
                                      AkashiRuleResult *f_result);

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
    AKASHI_CORE_EXPORT void akashi_rule_refuse(AkashiRuleResult *f_result, const char *f_reason, size_t f_reason_length);
    AKASHI_CORE_EXPORT void akashi_packet_set_fields(AkashiPacketResult *f_result, int f_field_count,
                                                     const char *const *f_fields, const size_t *f_field_lengths);

#ifdef __cplusplus
}

namespace akashi {

// The plugin as the C functions know it. Valid as long as the context.
inline AkashiPlugin *scriptHandle(PluginContext &f_context)
{
    return reinterpret_cast<AkashiPlugin *>(&f_context);
}

} // namespace akashi
#endif
