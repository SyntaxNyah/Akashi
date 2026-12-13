/* AI-generated: written by Claude. */
/*
 * What the functions in script_functions.h work with. Plain C, so a script
 * host can be written in anything that can call C.
 *
 * Text is UTF-8, passed as a pointer and a length. Text a function
 * returns stays valid until the next call, so copy it right away. Everything
 * runs on the main thread.
 */
#pragma once

#include "akashi/library_export.h"

#include <stddef.h>

#ifdef __cplusplus
namespace akashi {
class CommandCall;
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

#ifdef __cplusplus
}

namespace akashi {

// The plugin as the C functions know it. Valid as long as the context.
inline AkashiPlugin *scriptHandle(PluginContext &f_context)
{
    return reinterpret_cast<AkashiPlugin *>(&f_context);
}

// Who ran a command, as the C functions know it.
inline AkashiCommandContext *scriptHandle(CommandCall &f_call)
{
    return reinterpret_cast<AkashiCommandContext *>(&f_call);
}

} // namespace akashi
#endif
