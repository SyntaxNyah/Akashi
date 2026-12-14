// AI-generated: written by Claude.
#include "akashi/config_entry.h"
#include "core/actions/area_actions.h"
#include "core/actions/background_actions.h"
#include "packet_rig.h"
#include "server_commands/area_commands.h"
#include "server_commands/config_commands.h"
#include "server_packets/chat_packets.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTest>

namespace tests {
namespace unittests {

using namespace akashi;

// Anna, number 0, and Bob, number 1.
struct Rig : PacketRig
{
    AreaActions area{actions, players, settings};
    BackgroundActions background{actions, music, config, settings};
    commands::AreaCommands area_commands{area, background, movement, players, world};
    commands::ConfigCommands config_commands{config, pages, log};
    packets::ChatPackets chat{settings, ooc_chat, commands, pages, lists, filters, login, log};

    Rig()
    {
        commands.addArgumentType("person", "a player", [](const QString &f_text, CommandCall &) { return ArgumentReading{f_text, {}}; });
        area_commands.registerIn(commands);
        config_commands.registerIn(commands);
        chat.registerIn(packets.handlers());
        QObject::connect(&config, &ConfigStore::valueChanged, &lists, &ListSender::checkEverybody);
        actions.addDone("change_area_setting", 0, [this](const ActionInfo &f_info) { lists.checkArea(f_info.area_id); }, "test");
        joinOne("Anna");
        joinOne("Bob");
        got(0);
        got(1);
    }

    // The only list that somebody got, by the name of its entries.
    QMap<QString, QJsonObject> list(const QString &f_page, int f_client = 0)
    {
        QMap<QString, QJsonObject> l_entries;
        const QStringList l_lists = got(f_client).filter("STL|" + f_page + "|");
        if (l_lists.size() == 1) {
            const QStringList l_fields = l_lists.first().split('|').mid(2);
            for (const QString &l_field : l_fields) {
                const QJsonObject l_entry = QJsonDocument::fromJson(l_field.toUtf8()).object();
                l_entries.insert(l_entry.value(f_page.isEmpty() ? "page" : "name").toString(), l_entry);
            }
        }
        return l_entries;
    }
    QMap<QString, QJsonObject> ask(const QString &f_page, int f_client = 0)
    {
        got(f_client);
        send("STL", f_page.isEmpty() ? QStringList() : QStringList(f_page), f_client);
        return list(f_page, f_client);
    }
    void run(const QStringList &f_command, int f_client = 0) { send("CMD", QStringList("name") + f_command, f_client); }
};

class tst_SettingPages : public QObject
{
    Q_OBJECT

  private Q_SLOTS:
    void areaPageShowsWhatAPlayerMayChange();
    void areaPageNamesTheCommandOfAValue();
    void switchesTakeYesAndNo();
    void serverPageNeedsAPermission();
    void dangerousSettingsStayInTheFile();
    void secretsAreNeverShown();
    void configChecksTheValue();
    void configIsLoggedWithoutSecrets();
    void everybodyWhoAskedHearsOfAChange();
    void typesSayHowToEdit();
    void onlyWhatMayBeEmptyCanBeCleared();
    void groupsHaveAPicture();
    void aPageCloses();
    void pluginSettingsTakeSuperUnlessTheySayOtherwise();
};

static QString commandOf(const QJsonObject &f_setting, const QString &f_value)
{
    const QJsonValue l_own = f_setting.value("commands").toObject().value(f_value);
    QStringList l_parts;
    const QJsonArray l_command = l_own.isArray() ? l_own.toArray() : f_setting.value("command").toArray();
    for (const QJsonValue &l_part : l_command) {
        l_parts.append(l_part.toString());
    }
    return l_parts.join(' ');
}

void tst_SettingPages::areaPageShowsWhatAPlayerMayChange()
{
    Rig l_rig;
    auto l_settings = l_rig.ask("area");
    QCOMPARE(l_settings["shouts_allowed"].value("value"), "yes");
    QCOMPARE(l_settings["shouts_allowed"].value("type"), "yes_no");
    QCOMPARE(l_settings["document"].value("value"), "");
    QCOMPARE(l_settings["document"].value("group"), "Case");
    QCOMPARE(l_rig.ask("server")["Dice/max_dice"].value("group"), "Dice");
    l_settings = l_rig.ask("area");
    QCOMPARE(commandOf(l_settings["shouts_allowed"], "no"), "toggle_shouts");
    QVERIFY(!l_settings["shouts_allowed"].contains("refusal"));

    l_rig.refused = {permission::cm_toggle_shouts, permission::chat_moderator};
    l_settings = l_rig.ask("area");
    QCOMPARE(l_settings["shouts_allowed"].value("refusal"), "Only a CM of this area can change this.");
    QVERIFY(!l_settings["shouts_allowed"].contains("command"));
    QCOMPARE(l_settings["blankposting_allowed"].value("refusal"), "This takes the permission chat_moderator.");
}

void tst_SettingPages::areaPageNamesTheCommandOfAValue()
{
    Rig l_rig;
    QJsonObject l_lock = l_rig.ask("area")["lock_state"];
    QCOMPARE(l_lock.value("value"), "free");
    QCOMPARE(commandOf(l_lock, "locked"), "area_lock");
    QCOMPARE(commandOf(l_lock, "free"), "area_unlock");

    // Those that are left still work.
    l_rig.refused = {permission::cm_lock};
    l_lock = l_rig.ask("area")["lock_state"];
    QCOMPARE(commandOf(l_lock, "locked"), "");
    QCOMPARE(commandOf(l_lock, "free"), "area_unlock");
    QVERIFY(!l_lock.contains("refusal"));

    l_rig.world.areaById(0)->setSwitch(&AreaSettings::background_locked, true);
    QCOMPARE(commandOf(l_rig.ask("area")["background"], "x"), "background");
    l_rig.refused = {permission::change_locked_background};
    QCOMPARE(l_rig.ask("area")["background"].value("refusal"), "This area's background is locked.");
}

void tst_SettingPages::switchesTakeYesAndNo()
{
    Rig l_rig;
    const Area *l_area = l_rig.world.areaById(0);
    l_rig.run({"toggle_shouts", "no"});
    QVERIFY(!l_area->isShoutAllowed());
    // Two people who want the same do not undo each other.
    l_rig.run({"toggle_shouts", "no"}, 1);
    QVERIFY(!l_area->isShoutAllowed());
    l_rig.run({"toggle_shouts", "yes"});
    QVERIFY(l_area->isShoutAllowed());
    l_rig.run({"toggle_shouts"});
    QVERIFY(!l_area->isShoutAllowed());
}

void tst_SettingPages::serverPageNeedsAPermission()
{
    Rig l_rig;
    QCOMPARE(l_rig.ask("").keys(), QStringList({"area", "server"}));

    l_rig.refused = {permission::super, permission::settings_server, permission::motd};
    QCOMPARE(l_rig.ask("").keys(), QStringList("area"));
    QVERIFY(l_rig.ask("server").isEmpty());

    // Only what they may change, and nothing about the rest.
    l_rig.refused = {permission::super, permission::settings_server};
    QCOMPARE(l_rig.ask("server").keys(), QStringList("Options/motd"));
    l_rig.refused = {permission::super, permission::motd};
    const auto l_settings = l_rig.ask("server");
    QVERIFY(l_settings.contains("Options/server_name"));
    QVERIFY(!l_settings.contains("Options/motd"));
    QVERIFY(!l_settings.contains("Options/multiclient_limit"));
    QVERIFY(!l_settings.contains("Options/trusted_proxies"));

    l_rig.run({"config", "server", "Options/multiclient_limit", "1"});
    QCOMPARE(l_rig.settings.multiclient_limit(), 5);
    QCOMPARE(l_rig.got(0).filter("CT|"), QStringList(l_rig.fromServer("There is no setting called Options/multiclient_limit for you.")));
}

void tst_SettingPages::dangerousSettingsStayInTheFile()
{
    Rig l_rig;
    const auto l_settings = l_rig.ask("server");
    for (const char *l_name : {"auth", "modpass", "trusted_proxies", "proxy_header", "bind_ip", "port", "webao_port", "console_socket", "client_versions", "packet_rate_limit_hard"}) {
        const QString l_key = QString("Options/") + l_name;
        QVERIFY2(l_settings.contains(l_key), l_name);
        QVERIFY2(l_settings[l_key].contains("refusal") && !l_settings[l_key].contains("command"), l_name);
        l_rig.run({"config", "server", l_key, "1"});
        QCOMPARE(l_rig.got(0), QStringList(l_rig.fromServer("This can only be changed in the config file on the server.")));
    }
    QCOMPARE(l_rig.settings.modpass(), "changeme");
}

void tst_SettingPages::secretsAreNeverShown()
{
    Rig l_rig;
    l_rig.got(0);
    l_rig.send("STL", {"server"});
    QVERIFY(!l_rig.got(0).join(' ').contains("changeme"));
    l_rig.run({"config", "server"});
    l_rig.run({"config", "server", "Options/modpass"});
    const QString l_answers = l_rig.got(0).join(' ');
    QVERIFY(l_answers.contains("Options/modpass = (set, not shown)"));
    QVERIFY(!l_answers.contains("changeme"));
}

void tst_SettingPages::configChecksTheValue()
{
    Rig l_rig;
    l_rig.run({"config", "server", "Dice/max_dice", "0"});
    QCOMPARE(l_rig.got(0), QStringList(l_rig.fromServer("Dice/max_dice has to be a number, 1 or more.")));
    l_rig.run({"config", "server", "Dice/max_dice", "7"});
    QCOMPARE(l_rig.settings.max_dice(), 7);
    l_rig.run({"config", "server", "Options/server_name", "My", "Server"});
    QCOMPARE(l_rig.settings.server_name(), "My Server");
    l_rig.run({"config", "server", "Options/server_description", "\"\""});
    QCOMPARE(l_rig.settings.server_description(), "");
    // Too short to change it back would be a trap.
    l_rig.run({"config", "server", "Options/maximum_characters", "3"});
    QCOMPARE(l_rig.settings.maximum_characters(), 256);
}

void tst_SettingPages::configIsLoggedWithoutSecrets()
{
    Rig l_rig;
    QVERIFY(l_rig.config.declarePlugin("hook", {{"url", QString("old"), "The address.", {}, {.is_secret = true}}}));
    l_rig.run({"config", "server", "Dice/max_dice", "7"});
    l_rig.run({"config", "plugin/hook", "url", "hush"});
    QCOMPARE(l_rig.config.get<QString>("plugins/hook", "url"), "hush");

    QStringList l_lines;
    const QList<LogEntry> l_entries = l_rig.log.recent("Basement");
    for (const LogEntry &l_entry : l_entries) {
        l_lines.append(l_entry.values.value("args"));
    }
    QVERIFY(l_lines.contains("server Dice/max_dice was changed from \"100\" to \"7\""));
    QVERIFY(l_lines.contains("plugin/hook url was changed"));
    QVERIFY(!l_lines.join(' ').contains("hush"));
}

void tst_SettingPages::everybodyWhoAskedHearsOfAChange()
{
    Rig l_rig;
    QVERIFY(!l_rig.ask("area", 0).isEmpty());
    QVERIFY(!l_rig.ask("server", 0).isEmpty());
    l_rig.run({"toggle_shouts", "no"}, 1);
    l_rig.run({"config", "server", "Dice/max_dice", "7"}, 1);
    QTRY_COMPARE(l_rig.connections[0]->written.size(), 2);
}

void tst_SettingPages::typesSayHowToEdit()
{
    Rig l_rig;
    QVERIFY(l_rig.config.declarePlugin("kinds", {{"share", 0.5, "A share.", inRange(0, 0.75)},
                                                 {"color", QString("255"), "A color.", {}, {.kind = SettingKind::Color}},
                                                 {"at", QTime(4, 30), "A time."}}));
    const auto l_server = l_rig.ask("server");
    const auto l_type = [&](const char *f_name) { return l_server[f_name].value("type").toString(); };
    QCOMPARE(l_type("Password/pass_required_numbers"), "yes_no");
    QCOMPARE(l_type("Options/logging"), "choice");
    QCOMPARE(l_type("Dice/max_dice"), "number");
    QCOMPARE(l_type("Database/backup_time"), "time");
    QCOMPARE(l_type("Options/server_name"), "text");
    QCOMPARE(l_type("Options/motd"), "long_text");
    QCOMPARE(l_type("Advertiser/ms_ip"), "url");
    QCOMPARE(l_type("Options/trusted_proxies"), "list");
    QCOMPARE(l_type("Options/client_versions"), "table");
    QCOMPARE(l_rig.ask("area")["area_message"].value("type"), "long_text");

    const auto l_plugin = l_rig.ask("plugin/kinds");
    QCOMPARE(l_plugin["share"].value("type"), "decimal");
    QCOMPARE(l_plugin["share"].value("title"), "Share");
    QCOMPARE(l_plugin["color"].value("type"), "color");
    QCOMPARE(l_plugin["at"].value("value"), "04:30");
    l_rig.got(0);
    l_rig.run({"config", "plugin/kinds", "share", "2"});
    QCOMPARE(l_rig.got(0), QStringList(l_rig.fromServer("share has to be a number from 0 to 0.75.")));

    l_rig.run({"config", "server", "Options/motd", "One\nTwo"});
    QCOMPARE(l_rig.settings.motd(), "One\nTwo");
}

void tst_SettingPages::onlyWhatMayBeEmptyCanBeCleared()
{
    Rig l_rig;
    const auto l_settings = l_rig.ask("server");
    for (const char *l_name : {"Options/asset_url", "Options/motd", "Database/backup_time"}) {
        QVERIFY2(l_settings[l_name].contains("commands"), l_name);
    }
    for (const char *l_name : {"Advertiser/ms_ip", "Options/logging", "Dice/max_dice"}) {
        QVERIFY2(!l_settings[l_name].contains("commands"), l_name);
    }
    l_rig.run({"config", "server", "Database/backup_time", "half past four"});
    QCOMPARE(l_rig.got(0), QStringList(l_rig.fromServer("Database/backup_time has to be a time like 04:30.")));
}

void tst_SettingPages::groupsHaveAPicture()
{
    Rig l_rig;
    const auto l_server = l_rig.ask("server");
    QCOMPARE(l_server["Dice/max_value"].value("title"), "Most sides");
    QCOMPARE(l_server["Dice/max_value"].value("icon"), "dice");
    QVERIFY(!l_server["Dice/max_dice"].contains("icon"));

    QVERIFY(l_rig.config.declarePlugin("two", {{"a", true, "A.", {}, {.group = "First"}},
                                               {"b", true, "B.", {}, {.group = "First", .icon = "star"}},
                                               {"c", true, "C.", {}, {.group = "Second"}}}));
    const auto l_plugin = l_rig.ask("plugin/two");
    QCOMPARE(l_plugin["a"].value("icon"), "star");
    QVERIFY(!l_plugin["b"].contains("icon"));
    QVERIFY(!l_plugin["c"].contains("icon"));
}

void tst_SettingPages::aPageCloses()
{
    Rig l_rig;
    QVERIFY(!l_rig.ask("server").isEmpty());
    l_rig.refused = {permission::super, permission::settings_server, permission::motd};
    l_rig.lists.checkPerson(l_rig.person(0));
    QTRY_VERIFY(!l_rig.connections[0]->written.isEmpty());
    QCOMPARE(l_rig.got(0), QStringList("STL|server"));
}

void tst_SettingPages::pluginSettingsTakeSuperUnlessTheySayOtherwise()
{
    Rig l_rig;
    QVERIFY(l_rig.config.declarePlugin("dice", {{"loud", true, "Shout."},
                                                {"sides", 6, "Sides.", atLeast(2), {.permission = permission::settings_plugins, .needs_restart = true}}}));
    QCOMPARE(l_rig.ask("plugin/dice").keys(), QStringList({"loud", "sides"}));
    l_rig.refused = {permission::super};
    const auto l_settings = l_rig.ask("plugin/dice");
    QCOMPARE(l_settings.keys(), QStringList("sides"));
    QCOMPARE(l_settings["sides"].value("min"), 2);
    QCOMPARE(l_settings["sides"].value("restart"), true);
    QCOMPARE(commandOf(l_settings["sides"], "8"), "config plugin/dice sides");
    QVERIFY(l_rig.ask("").contains("plugin/dice"));

    // No way to the other files.
    QVERIFY(l_rig.ask("plugin/../config").isEmpty());
    QVERIFY(l_rig.ask("plugins/dice").isEmpty());
}

}
}

QTEST_MAIN(tests::unittests::tst_SettingPages)

#include "tst_setting_pages.moc"
