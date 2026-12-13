#include "akashi/plugin_info.h"


#include <QLoggingCategory>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>

Q_DECLARE_LOGGING_CATEGORY(pluginsLibrary)

namespace akashi {

static QStringList readList(const QJsonObject &f_fields, const QString &f_name)
{
    QStringList l_list;
    const QJsonArray l_array = f_fields.value(f_name).toArray();
    for (const auto &l_value : l_array) {
        l_list.append(l_value.toString());
    }
    return l_list;
}

PluginInfo readPluginFields(const QJsonObject &f_fields, const QString &f_file_path)
{
    static const QStringList s_known = {
        QStringLiteral("id"),
        QStringLiteral("version"),
        QStringLiteral("about"),
        QStringLiteral("uses"),
        QStringLiteral("needs"),
        QStringLiteral("offers"),
        QStringLiteral("runtime"),
    };
    const QStringList l_fields = f_fields.keys();
    for (const QString &l_field : l_fields) {
        if (!s_known.contains(l_field)) {
            qCWarning(pluginsLibrary).noquote() << f_file_path << "has a field nobody reads:" << l_field << "- known are" << s_known.join(QStringLiteral(", "));
        }
    }

    PluginInfo l_info;
    l_info.file_path = f_file_path;
    l_info.id = f_fields.value(QStringLiteral("id")).toString();
    l_info.about = f_fields.value(QStringLiteral("about")).toString();
    l_info.uses = readList(f_fields, QStringLiteral("uses"));
    l_info.needs = readList(f_fields, QStringLiteral("needs"));
    l_info.offers = readList(f_fields, QStringLiteral("offers"));
    const QString l_version = f_fields.value(QStringLiteral("version")).toString();
    if (!l_version.isEmpty()) {
        const QStringList l_parts = l_version.split(QLatin1Char('.'));
        l_info.version = {l_parts.value(0).toInt(), l_parts.value(1).toInt(), l_parts.value(2).toInt()};
    }
    return l_info;
}

std::optional<PluginInfo> readScriptHeader(const QString &f_file_path)
{
    QFile l_file(f_file_path);
    if (!l_file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return std::nullopt;
    }
    // The declaration header must sit near the top of the file.
    const QString l_head = QString::fromUtf8(l_file.read(4096));
    const int l_marker = l_head.indexOf(QStringLiteral("akashi-plugin"));
    if (l_marker < 0) {
        // Not a plugin, just a script somebody parked here.
        return std::nullopt;
    }

    // The JSON object after the marker, with matched braces so nested
    // objects survive.
    const int l_open = l_head.indexOf(QLatin1Char('{'), l_marker);
    int l_close = -1;
    int l_depth = 0;
    for (int i = l_open; l_open >= 0 && i < l_head.size(); i++) {
        if (l_head[i] == QLatin1Char('{')) {
            l_depth++;
        }
        else if (l_head[i] == QLatin1Char('}')) {
            if (--l_depth == 0) {
                l_close = i;
                break;
            }
        }
    }
    if (l_close < 0) {
        qCWarning(pluginsLibrary) << "No declaration object after the akashi-plugin marker in" << f_file_path;
        return std::nullopt;
    }

    QJsonParseError l_error;
    const QJsonDocument l_doc = QJsonDocument::fromJson(l_head.mid(l_open, l_close - l_open + 1).toUtf8(), &l_error);
    if (l_error.error != QJsonParseError::NoError || !l_doc.isObject()) {
        qCWarning(pluginsLibrary) << "Unreadable declaration header in" << f_file_path << ":" << l_error.errorString();
        return std::nullopt;
    }
    const QJsonObject l_md = l_doc.object();

    const QFileInfo l_file_info(f_file_path);
    QString l_runtime = l_md.value(QStringLiteral("runtime")).toString();
    if (l_runtime.isEmpty()) {
        const QString l_suffix = l_file_info.suffix().toLower();
        l_runtime = l_suffix == QStringLiteral("py")    ? QStringLiteral("python")
                    : l_suffix == QStringLiteral("lua") ? QStringLiteral("lua")
                                                        : QString();
    }
    if (l_runtime.isEmpty()) {
        qCWarning(pluginsLibrary) << "No runtime for script plugin" << f_file_path;
        return std::nullopt;
    }

    // Everything but the marker itself has a sensible default, so the
    // smallest plugin is one script file with a one-line header.
    PluginInfo l_info = readPluginFields(l_md, f_file_path);
    if (l_info.id.isEmpty()) {
        l_info.id = l_file_info.completeBaseName();
    }
    l_info.entry_path = f_file_path;
    l_info.runtime = l_runtime;
    // Every script needs its host; authors never write it out.
    const QString l_host = QStringLiteral("script-host.") + l_runtime;
    if (!l_info.needs.contains(l_host)) {
        l_info.needs.prepend(l_host);
    }
    return l_info;
}

QList<PluginInfo> findScriptPlugins(const QString &f_plugin_dir, const QString &f_runtime, const QString &f_pattern)
{
    const QDir l_dir(f_plugin_dir + QLatin1Char('/') + f_runtime);
    QDir().mkpath(l_dir.path());
    QList<PluginInfo> l_plugins;
    const QStringList l_files = l_dir.entryList({f_pattern}, QDir::Files, QDir::Name);
    for (const QString &l_file : l_files) {
        const auto l_info = readScriptHeader(l_dir.absoluteFilePath(l_file));
        if (l_info && l_info->runtime == f_runtime) {
            l_plugins.append(*l_info);
        }
    }
    return l_plugins;
}

} // namespace akashi
