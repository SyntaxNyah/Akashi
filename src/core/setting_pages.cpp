// AI-generated: written by Claude.
#include "core/setting_pages.h"

#include "akashi/config_entry.h"
#include "akashi/permissions.h"
#include "commands/command_registry.h"
#include "core/client_identity.h"
#include "settings/config_store.h"
#include "world/area.h"
#include "world/area_settings.h"

#include <QJsonArray>
#include <QJsonDocument>

#include <algorithm>
#include <functional>

namespace akashi {

static const QString AREA = QStringLiteral("area");
static const QString SERVER = QStringLiteral("server");
static const QString PLUGIN = QStringLiteral("plugin/");
static const QString PLUGIN_FILES = QStringLiteral("plugins/");
static const QString YES = QStringLiteral("yes");
static const QString NO = QStringLiteral("no");
// What somebody types for "nothing", because a command drops empty arguments.
static const QString NOTHING = QStringLiteral("\"\"");

SettingPages::SettingPages(ConfigStore &f_config, const CommandRegistry &f_commands) :
    m_config(f_config),
    m_commands(f_commands)
{}

QString SettingPages::fileOf(const QString &f_page) const
{
    if (f_page == SERVER) {
        return QStringLiteral("config");
    }
    if (!f_page.startsWith(PLUGIN)) {
        return {};
    }
    const QString l_file = PLUGIN_FILES + f_page.mid(PLUGIN.size());
    return m_config.declaredNames().contains(l_file) ? l_file : QString();
}

std::optional<QString> SettingPages::refusalFor(const ClientIdentity &f_identity, const ConfigEntry &f_entry)
{
    // A list does not fit into one line of text.
    if (f_entry.options().only_in_file || f_entry.typeId() == QMetaType::QVariantList) {
        return QStringLiteral("This can only be changed in the config file on the server.");
    }
    const QString l_permission = f_entry.options().permission;
    if (!f_identity.canPerform(l_permission.isEmpty() ? permission::super : l_permission)) {
        return QStringLiteral("You do not have permission to change this setting.");
    }
    return std::nullopt;
}

bool SettingPages::maySee(const ClientIdentity &f_identity, const ConfigEntry &f_entry)
{
    return f_identity.canPerform(permission::super) || !refusalFor(f_identity, f_entry);
}

bool SettingPages::mayOpen(const ClientIdentity &f_identity, const QString &f_page) const
{
    if (f_page == AREA) {
        return true;
    }
    const QString l_file = fileOf(f_page);
    const QList<ConfigEntry> l_entries = l_file.isEmpty() ? QList<ConfigEntry>() : m_config.entries(l_file);
    return std::any_of(l_entries.cbegin(), l_entries.cend(), std::bind_front(&SettingPages::maySee, std::cref(f_identity)));
}

// "Options/server_name" is "Server name", and "Advertiser/ms_ip" is "Master server IP".
static QString titleOf(const QString &f_name)
{
    static const QHash<QString, QString> s_words{{"afk", "AFK"}, {"cloudflare", "Cloudflare"}, {"id", "ID"}, {"ip", "IP"}, {"modpass", "moderator password"}, {"motd", "message of the day"}, {"ms", "master server"}, {"pass", "password"}, {"url", "URL"}, {"webao", "WebAO"}};
    QStringList l_words = f_name.section(QLatin1Char('/'), -1).split(QLatin1Char('_'));
    for (QString &l_word : l_words) {
        l_word = s_words.value(l_word, l_word);
    }
    QString l_title = l_words.join(QLatin1Char(' '));
    if (!l_title.isEmpty()) {
        l_title[0] = l_title.at(0).toUpper();
    }
    return l_title;
}

// What people change most comes first, and what only the file can change comes
// last in its group. Other groups keep their order behind these.
static void sortForForm(QList<ConfigEntry> &f_entries)
{
    static const QStringList s_groups{"General", "Players", "Chat", "Dice", "Logging", "Login", "Passwords", "Server list", "Database", "Network"};
    const auto l_place = [](const ConfigEntry &f_entry) {
        const qsizetype l_group = s_groups.indexOf(f_entry.options().group);
        return std::pair(l_group < 0 ? s_groups.size() : l_group, f_entry.options().only_in_file);
    };
    std::stable_sort(f_entries.begin(), f_entries.end(), [&](const ConfigEntry &f_first, const ConfigEntry &f_second) {
        return l_place(f_first) < l_place(f_second);
    });
}

QList<QJsonObject> SettingPages::pagesFor(const ClientIdentity &f_identity) const
{
    QList<QJsonObject> l_pages;
    const auto l_add = [&](const QString &f_page, const QString &f_title) {
        if (mayOpen(f_identity, f_page)) {
            l_pages.append({{QStringLiteral("page"), f_page}, {QStringLiteral("title"), f_title}});
        }
    };
    l_add(AREA, QStringLiteral("This area"));
    l_add(SERVER, QStringLiteral("Server"));
    const QStringList l_files = m_config.declaredNames();
    for (const QString &l_file : l_files) {
        if (l_file.startsWith(PLUGIN_FILES)) {
            const QString l_plugin = l_file.mid(PLUGIN_FILES.size());
            l_add(PLUGIN + l_plugin, titleOf(l_plugin.section(QLatin1Char('.'), -1)));
        }
    }
    return l_pages;
}

// Our own groups have their pictures here, and the first setting of a group
// carries it.
static void addIcons(QList<QJsonObject> &f_settings)
{
    static const QHash<QString, QString> s_icons{
        {"General", "gear"},
        {"Players", "person"},
        {"Dice", "dice"},
        {"Logging", "page"},
        {"Login", "lock"},
        {"Passwords", "shield"},
        {"Server list", "list"},
        {"Database", "disk"},
        {"Network", "globe"},
        {"Basics", "gear"},
        {"Stage", "picture"},
        {"Case", "scales"},
        {"Chat", "chat"},
        {"Music", "note"},
    };
    QHash<QString, QString> l_icons;
    for (QJsonObject &l_setting : f_settings) {
        const QString l_icon = l_setting.take(QStringLiteral("icon")).toString();
        QString &l_known = l_icons[l_setting.value(QStringLiteral("group")).toString()];
        l_known = l_known.isEmpty() ? l_icon : l_known;
    }
    for (QJsonObject &l_setting : f_settings) {
        const QString l_group = l_setting.value(QStringLiteral("group")).toString();
        if (l_icons.contains(l_group)) {
            const QString l_icon = l_icons.take(l_group);
            const QString l_shown = l_icon.isEmpty() ? s_icons.value(l_group) : l_icon;
            if (!l_shown.isEmpty()) {
                l_setting.insert(QStringLiteral("icon"), l_shown);
            }
        }
    }
}

QList<QJsonObject> SettingPages::settingsFor(const ClientIdentity &f_identity, const QString &f_page) const
{
    if (!mayOpen(f_identity, f_page)) {
        return {};
    }
    QList<QJsonObject> l_settings = f_page == AREA ? areaSettings(f_identity) : fileSettings(f_identity, f_page);
    addIcons(l_settings);
    return l_settings;
}

static QString textOf(const QVariant &f_value)
{
    switch (f_value.typeId()) {
    case QMetaType::Bool:
        return f_value.toBool() ? YES : NO;
    case QMetaType::QVariantList:
        return QString::fromUtf8(QJsonDocument(QJsonArray::fromVariantList(f_value.toList())).toJson(QJsonDocument::Compact));
    case QMetaType::QTime:
        return f_value.toTime().toString(QStringLiteral("HH:mm"));
    default:
        return f_value.toString();
    }
}

static QString typeOf(const ConfigEntry &f_entry)
{
    if (f_entry.typeId() == QMetaType::Bool) {
        return QStringLiteral("yes_no");
    }
    if (!f_entry.check().words.isEmpty()) {
        return QStringLiteral("choice");
    }
    switch (f_entry.options().kind) {
    case SettingKind::LongText:
        return QStringLiteral("long_text");
    case SettingKind::Url:
        return QStringLiteral("url");
    case SettingKind::Color:
        return QStringLiteral("color");
    case SettingKind::List:
        return QStringLiteral("list");
    case SettingKind::FromValue:
        break;
    }
    switch (f_entry.typeId()) {
    case QMetaType::Int:
        return QStringLiteral("number");
    case QMetaType::Double:
        return QStringLiteral("decimal");
    case QMetaType::QTime:
        return QStringLiteral("time");
    case QMetaType::QVariantList:
        return QStringLiteral("table");
    default:
        return QStringLiteral("text");
    }
}

QList<QJsonObject> SettingPages::fileSettings(const ClientIdentity &f_identity, const QString &f_page) const
{
    QList<QJsonObject> l_settings;
    const QString l_file = fileOf(f_page);
    QList<ConfigEntry> l_entries = m_config.entries(l_file);
    sortForForm(l_entries);
    for (const ConfigEntry &l_entry : std::as_const(l_entries)) {
        if (!maySee(f_identity, l_entry)) {
            continue;
        }
        const QString l_value = textOf(m_config.value(l_file, l_entry.key()));
        QJsonObject l_setting{{QStringLiteral("name"), l_entry.key()},
                              {QStringLiteral("title"), l_entry.options().title.isEmpty() ? titleOf(l_entry.key()) : l_entry.options().title},
                              {QStringLiteral("type"), typeOf(l_entry)},
                              {QStringLiteral("description"), l_entry.description()}};
        if (!l_entry.options().group.isEmpty()) {
            l_setting.insert(QStringLiteral("group"), l_entry.options().group);
        }
        l_setting.insert(QStringLiteral("icon"), l_entry.options().icon);
        if (l_entry.options().is_secret) {
            l_setting.insert(QStringLiteral("secret"), true);
            l_setting.insert(QStringLiteral("is_set"), !l_value.isEmpty());
        }
        else {
            l_setting.insert(QStringLiteral("value"), l_value);
        }
        const ConfigEntry::Check &l_check = l_entry.check();
        if (!l_check.words.isEmpty()) {
            l_setting.insert(QStringLiteral("choices"), QJsonArray::fromStringList(l_check.words));
        }
        if (l_check.smallest) {
            l_setting.insert(QStringLiteral("min"), *l_check.smallest);
        }
        if (l_check.largest) {
            l_setting.insert(QStringLiteral("max"), *l_check.largest);
        }
        if (l_entry.options().needs_restart) {
            l_setting.insert(QStringLiteral("restart"), true);
        }
        if (const auto l_refusal = refusalFor(f_identity, l_entry)) {
            l_setting.insert(QStringLiteral("refusal"), *l_refusal);
        }
        else {
            const QJsonArray l_command{QStringLiteral("config"), f_page, l_entry.key()};
            l_setting.insert(QStringLiteral("command"), l_command);
            const bool l_is_text = l_entry.typeId() == QMetaType::QString || l_entry.typeId() == QMetaType::QTime;
            if (l_is_text && l_entry.checkValue(QString())) {
                QJsonArray l_clear = l_command;
                l_clear.append(NOTHING);
                l_setting.insert(QStringLiteral("commands"), QJsonObject{{QString(), l_clear}});
            }
        }
        l_settings.append(l_setting);
    }
    return l_settings;
}

// One setting of an area, and the commands that change it.
struct AreaSettingRow
{
    QString group;
    QString name;
    QString title;
    QString type;
    QString description;
    QString value;
    QStringList choices = {};
    // Takes the new value.
    QString command = {};
    // For one value each, when it has a command of its own.
    QMap<QString, QString> commands = {};
};

static QString refusalText(const RequiredPermissions &f_permissions)
{
    const QStringList l_powers = permission::defaultCmPowers();
    const bool l_is_for_cms = std::any_of(f_permissions.groups.cbegin(), f_permissions.groups.cend(), [&l_powers](const QStringList &f_group) {
        return std::all_of(f_group.cbegin(), f_group.cend(), [&l_powers](const QString &f_permission) { return l_powers.contains(f_permission); });
    });
    return l_is_for_cms ? QStringLiteral("Only a CM of this area can change this.") : QStringLiteral("This takes the permission %1.").arg(f_permissions.describe());
}

QList<QJsonObject> SettingPages::areaSettings(const ClientIdentity &f_identity) const
{
    const Area &l_area = *f_identity.area();
    const QString l_yes_no = QStringLiteral("yes_no");
    const QString l_choice = QStringLiteral("choice");
    const QString l_text = QStringLiteral("text");
    const auto l_switch = [&](const char *f_group, const char *f_name, const char *f_title, const char *f_description, const char *f_command) {
        const QString l_name = QString::fromLatin1(f_name);
        return AreaSettingRow{.group = QString::fromLatin1(f_group), .name = l_name, .title = QString::fromLatin1(f_title), .type = l_yes_no, .description = QString::fromLatin1(f_description), .value = l_area.settings().*areaSwitches().value(l_name) ? YES : NO, .command = QString::fromLatin1(f_command)};
    };

    QList<AreaSettingRow> l_rows{
        {.group = "Basics", .name = "status", .title = "Status", .type = l_choice, .description = "What the area list says about this area.", .value = l_area.status().toLower(), .choices = {"idle", "rp", "casing", "looking-for-players", "recess", "gaming"}, .command = "status"},
        {.group = "Basics", .name = "lock_state", .title = "Who may enter", .type = l_choice, .description = "In a spectatable area only invited players may speak, a locked one only lets them in.", .value = l_area.lockStateName(), .choices = {"free", "spectatable", "locked"}, .commands = {{"free", "area_unlock"}, {"spectatable", "area_spectate"}, {"locked", "area_lock"}}},
        {.group = "Stage", .name = "background", .title = "Background", .type = l_text, .description = "The place that the characters stand in.", .value = l_area.background(), .command = "background"},
        {.group = "Stage", .name = "background_locked", .title = "Background locked", .type = l_yes_no, .description = "Only moderators can change the background then.", .value = l_area.isBgLocked() ? YES : NO, .commands = {{YES, "lock_background"}, {NO, "unlock_background"}}},
        l_switch("Stage", "ignore_background_list", "Any background", "Backgrounds that are not in the list of the server can be used.", "ignore_bglist"),
        {.group = "Stage", .name = "side", .title = "Position", .type = l_text, .description = "Everybody stands in this position, like wit or def. Empty for where they want.", .value = l_area.side(), .command = "side", .commands = {{QString(), "side"}}},
        {.group = "Case", .name = "evidence_mod", .title = "Evidence", .type = l_choice, .description = "Who may change the evidence: everybody, the CMs or the moderators. With hidden_cm, some of it is only shown to one side.", .value = l_area.evidenceModName(), .choices = {"ffa", "cm", "mod", "hidden_cm"}, .command = "evidence_mod"},
        {.group = "Case", .name = "document", .title = "Document", .type = "url", .description = "The address of the case document.", .value = l_area.document() == QStringLiteral("No document.") ? QString() : l_area.document(), .command = "doc", .commands = {{QString(), "cleardoc"}}},
        {.group = "Basics", .name = "area_message", .title = "Area message", .type = "long_text", .description = "What the area says about itself.", .value = l_area.settings().area_message, .command = "areamessage", .commands = {{QString(), "clearmessage"}}},
        l_switch("Basics", "send_area_message_on_join", "Show the area message", "Players see the area message when they come in.", "togglemessage"),
        l_switch("Music", "music_allowed", "Music", "Players may play songs.", "togglemusic"),
        l_switch("Music", "jukebox_enabled", "Jukebox", "Songs are put in a queue instead of being played at once.", "togglejukebox"),
        l_switch("Chat", "iniswap_allowed", "Iniswapping", "Players may look like another character than the one they took.", "allow_iniswap"),
        l_switch("Chat", "blankposting_allowed", "Empty messages", "Players may send messages without text.", "allow_blankposting"),
        l_switch("Chat", "shouts_allowed", "Shouts", "Players may use Objection! and the others.", "toggle_shouts"),
        l_switch("Chat", "wtce_allowed", "Testimony animations", "Players may use Witness Testimony and Cross Examination.", "toggle_wtce"),
        l_switch("Chat", "force_immediate", "Immediate text", "Text appears at once, without waiting for the animation in front of it.", "force_noint_pres"),
        l_switch("Chat", "medieval_mode", "Medieval mode", "Everybody speaks as they did long ago.", "medievalmode"),
    };

    const auto l_can_perform = std::bind_front(&ClientIdentity::canPerform, &f_identity);
    QList<QJsonObject> l_settings;
    for (AreaSettingRow &l_row : l_rows) {
        QString l_refusal;
        const auto l_may_use = [&](const QString &f_command) {
            const auto l_spec = m_commands.spec(f_command);
            const bool l_is_allowed = l_spec && l_spec->permissions.passes(l_can_perform);
            if (!l_is_allowed) {
                l_refusal = l_spec ? refusalText(l_spec->permissions) : QStringLiteral("This server has no command to change it.");
            }
            return l_is_allowed;
        };
        const QString l_command = !l_row.command.isEmpty() && l_may_use(l_row.command) ? l_row.command : QString();
        QJsonObject l_commands;
        for (auto l_entry = l_row.commands.cbegin(); l_entry != l_row.commands.cend(); ++l_entry) {
            if (l_may_use(l_entry.value())) {
                l_commands.insert(l_entry.key(), QJsonArray{l_entry.value()});
            }
        }
        // The same question as the rule check_background asks.
        if (l_row.name == QStringLiteral("background") && l_area.isBgLocked() && !f_identity.canPerform(permission::change_locked_background)) {
            l_refusal = QStringLiteral("This area's background is locked.");
        }
        // One of several may still work.
        else if (!l_command.isEmpty() || !l_commands.isEmpty()) {
            l_refusal.clear();
        }

        QJsonObject l_setting{{QStringLiteral("group"), l_row.group},
                              {QStringLiteral("name"), l_row.name},
                              {QStringLiteral("title"), l_row.title},
                              {QStringLiteral("type"), l_row.type},
                              {QStringLiteral("description"), l_row.description},
                              {QStringLiteral("value"), l_row.value}};
        if (!l_row.choices.isEmpty()) {
            l_setting.insert(QStringLiteral("choices"), QJsonArray::fromStringList(l_row.choices));
        }
        if (!l_refusal.isEmpty()) {
            l_setting.insert(QStringLiteral("refusal"), l_refusal);
            l_settings.append(l_setting);
            continue;
        }
        if (!l_command.isEmpty()) {
            l_setting.insert(QStringLiteral("command"), QJsonArray{l_command});
        }
        if (!l_commands.isEmpty()) {
            l_setting.insert(QStringLiteral("commands"), l_commands);
        }
        l_settings.append(l_setting);
    }
    return l_settings;
}

} // namespace akashi
