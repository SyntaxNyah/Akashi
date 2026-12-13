// AI-generated: written by Claude.
#include "akashi/script_functions.h"

#include "akashi/command_call.h"
#include "akashi/plugin_context.h"
#include "scripts/script_text.h"

#include <QLoggingCategory>

// The C functions of script_functions.h. Each one only translates between C
// and PluginContext or CommandCall, which hold all the checks.

static Q_LOGGING_CATEGORY(scriptsLibrary, "akashi.scripting")

    using namespace akashi;

const char *akashi::giveBytes(const QByteArray &f_bytes, size_t *f_out_length)
{
    static QByteArray s_last;
    s_last = f_bytes;
    if (f_out_length) {
        *f_out_length = size_t(s_last.size());
    }
    return s_last.constData();
}

const char *akashi::giveText(const QString &f_text, size_t *f_out_length)
{
    return giveBytes(f_text.toUtf8(), f_out_length);
}

static PluginContext *pluginOf(AkashiPlugin *f_plugin)
{
    return reinterpret_cast<PluginContext *>(f_plugin);
}

static CommandCall *commandOf(AkashiCommandContext *f_context)
{
    return reinterpret_cast<CommandCall *>(f_context);
}

// --- Commands ---

int akashi_register_command(AkashiPlugin *f_plugin, const char *f_name, size_t f_name_length,
                            const char *f_usage, size_t f_usage_length,
                            const char *f_description, size_t f_description_length,
                            AkashiCommandHandler f_handler, void *f_handler_data,
                            const char *f_permission, size_t f_permission_length, int f_min_args)
{
    CommandSpec l_spec;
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
    return pluginOf(f_plugin)->addCommand(l_spec, [f_handler, f_handler_data](CommandCall &f_call) {
        const CTexts l_arguments(f_call.arguments());
        f_handler(f_handler_data, scriptHandle(f_call),
                  l_arguments.count(), l_arguments.texts());
    });
}

// --- Log ---

void akashi_log(AkashiPlugin *, const char *f_text, size_t f_text_length)
{
    qCInfo(scriptsLibrary).noquote() << toString(f_text, f_text_length);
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
    return pluginOf(f_plugin)->declareSettings({ConfigEntry(toString(f_key, f_key_length), l_default, toString(f_description, f_description_length))});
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

// --- Inside a command handler ---

void akashi_reply(AkashiCommandContext *f_context, const char *f_text, size_t f_text_length)
{
    commandOf(f_context)->reply(toString(f_text, f_text_length));
}

int akashi_can_perform(AkashiCommandContext *f_context, const char *f_permission, size_t f_permission_length)
{
    return commandOf(f_context)->canPerform(toString(f_permission, f_permission_length));
}
