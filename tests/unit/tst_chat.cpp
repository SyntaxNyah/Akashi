// AI-generated: written by Claude.
#include "akashi/area_rule.h"
#include "packet_rig.h"
#include "server_packets/casing_packets.h"
#include "server_packets/chat_packets.h"

#include <QRegularExpression>
#include <QTest>

namespace tests {
namespace unittests {

using namespace akashi;

// Anna, number 0, and Bob, number 1.
struct Rig : PacketRig
{
    packets::ChatPackets chat{settings, ooc_chat, commands, pages, lists, filters, login, log};
    packets::CasingPackets casing{players};
    // The commands that ran, like "baninfo|1,hdid".
    QStringList commands_run;

    Rig()
    {
        chat.registerIn(packets.handlers());
        casing.registerIn(packets.handlers());
        for (const QString &l_name : {"baninfo", "charcurse", "g", "help", "login", "pm"}) {
            commands.registerCommand({.name = l_name}, [this, l_name](CommandContext &f_context) { commands_run.append(l_name + "|" + f_context.arguments().join(',')); }, "test");
        }
        joinOne();
        joinOne("Bob");
    }
};

class tst_Chat : public QObject
{
    Q_OBJECT

  private Q_SLOTS:
    void oocSanitizesTheName();
    void oocRefusesMutedEmptyAndImpersonation();
    void oocPasswordGoesToTheLoginPrompt();
    void oocSlashRunsACommand();
    void oocOversizedMessageDropsQuietly();
    void oocCommandsAreNoChat();
    void oocCommandsGoThroughTheFilters();
    void commandsAreLogged();
    void aCommandPacketRunsLikeATypedCommand();
    void aCommandPacketKeepsToTheRulesOfTheChat();
    void casingPreferencesNeedFiveNumbers();
    void caseAnnouncementAlertsMatchingClients();
    void caseAnnouncementNeedsAValidRole();
};

void tst_Chat::oocSanitizesTheName()
{
    Rig l_rig;
    l_rig.send("CT", {"na[m]e#$%&{}", "hello"});
    // Brackets, braces and escape characters leave the name.
    QCOMPARE(l_rig.player(0).oocName(), QString("name"));
    QCOMPARE(l_rig.got(1), QStringList("CT|name|hello|0"));
    l_rig.send("CT", {"name", ""});
    QVERIFY(l_rig.got(1).isEmpty());
}

void tst_Chat::oocRefusesMutedEmptyAndImpersonation()
{
    Rig l_rig;
    l_rig.player(0).setOocName("Anna");
    l_rig.send("CT", {"[]", "hello"});
    l_rig.send("CT", {"Judge", "hello"});
    QVERIFY(l_rig.got(0).isEmpty());
    l_rig.send("CT", {QString(31, 'a'), "hello"});
    QCOMPARE(l_rig.got(0), QStringList(l_rig.fromServer("Your name is too long! Please limit it to under 30 characters.")));

    l_rig.refused = {permission::ooc_chat};
    l_rig.send("CT", {"someone", "hello"});
    QCOMPARE(l_rig.got(0), QStringList(l_rig.fromServer("You are OOC muted, and cannot speak.")));
    l_rig.send("CT", {"someone", "/help"});
    QVERIFY(l_rig.commands_run.isEmpty());
    // None of the refused names was taken.
    QCOMPARE(l_rig.player(0).oocName(), QString("Anna"));

    // A moderator keeps the commands, and the login is open to everybody.
    l_rig.send("CT", {"Anna", "/login"});
    l_rig.person(0).setAuthenticated(true);
    l_rig.send("CT", {"Anna", "/help"});
    QCOMPARE(l_rig.commands_run, QStringList({"login|", "help|"}));
    QVERIFY(l_rig.got(1).isEmpty());
}

void tst_Chat::oocPasswordGoesToTheLoginPrompt()
{
    Rig l_rig;
    l_rig.person(0).is_in_login_prompt = true;
    l_rig.send("CT", {"someone", "hunter2"});

    QCOMPARE(l_rig.authenticator->asked, QList<QStringList>{{"hunter2"}});
    QVERIFY(l_rig.person(0).isAuthenticated());
    QVERIFY(!l_rig.person(0).is_in_login_prompt);
    QCOMPARE(l_rig.got(0), QStringList({"AUTH|1", l_rig.fromServer("Exiting login prompt.")}));
    QVERIFY(l_rig.got(1).isEmpty());
    QVERIFY(l_rig.commands_run.isEmpty());
}

void tst_Chat::oocSlashRunsACommand()
{
    Rig l_rig;
    l_rig.send("CT", {"someone", "/BanInfo 1  hdid"});
    // The command name is lowercased and the extra spaces collapse.
    QCOMPARE(l_rig.commands_run, QStringList("baninfo|1,hdid"));
    QVERIFY(l_rig.got(1).isEmpty());
}

void tst_Chat::oocOversizedMessageDropsQuietly()
{
    Rig l_rig;
    l_rig.send("CT", {"someone", QString(l_rig.settings.maximum_characters() + 1, 'a')});
    QVERIFY(l_rig.got(0).isEmpty());
    QVERIFY(l_rig.got(1).isEmpty());
}

void tst_Chat::oocCommandsAreNoChat()
{
    Rig l_rig;
    QStringList l_checked;
    const ActionCheck l_rule = [&l_checked](const ActionInfo &f_info) -> Refusal {
        l_checked.append(f_info.values["message"].toString());
        return "The gallery is silent.";
    };
    l_rig.world.floorById(0)->rules.append({.action = "say_ooc", .rule = "test", .settings = {}, .owner_id = "test", .function = l_rule});
    l_rig.send("CT", {"someone", "/help"});
    QCOMPARE(l_rig.commands_run, QStringList("help|"));
    // One that nobody registered is still a command and no chat.
    l_rig.send("CT", {"someone", "/notacommand argument"});
    QVERIFY(l_checked.isEmpty());
    l_rig.got(0);

    l_rig.send("CT", {"someone", "hello"});
    QCOMPARE(l_checked, QStringList("hello"));
    QCOMPARE(l_rig.got(0), QStringList(l_rig.fromServer("The gallery is silent.")));
    QVERIFY(l_rig.got(1).isEmpty());
}

void tst_Chat::oocCommandsGoThroughTheFilters()
{
    // They can carry chat, like /g. Plain chat is filtered by OocChatActions.
    Rig l_rig;
    const auto l_replace = [](const QString &f_text) -> std::optional<QString> {
        static const QRegularExpression s_bad("bad", QRegularExpression::CaseInsensitiveOption);
        return QString(f_text).replace(s_bad, QStringLiteral("❌"));
    };
    l_rig.filters.registerFilter("word-filter", 100, l_replace, true, "test", {TextChannel::Ic, TextChannel::Ooc});
    // Sanction filters stay IC-only and must never touch OOC.
    const auto l_gimp = [](const QString &) -> std::optional<QString> { return QStringLiteral("I am a heinous criminal."); };
    l_rig.filters.registerFilter("gimped", 200, l_gimp, false, "test");
    l_rig.person(0).setSanction("gimped", true);
    l_rig.send("CT", {"someone", "/g a Bad word"});
    QCOMPARE(l_rig.commands_run, QStringList("g|a,❌,word"));

    // One that takes the text away takes the command.
    const auto l_silence = [](const QString &) -> std::optional<QString> { return std::nullopt; };
    l_rig.filters.registerFilter("silence", 300, l_silence, true, "test", {TextChannel::Ooc});
    l_rig.send("CT", {"someone", "/g again"});
    QCOMPARE(l_rig.commands_run.size(), 1);
}

void tst_Chat::commandsAreLogged()
{
    Rig l_rig;
    l_rig.commands.registerCommand({.name = "secret", .sensitive_args_from = 1}, [](CommandContext &) {}, "test");
    l_rig.send("CT", {"Anna", "/secret name password"});
    const LogEntry l_entry = l_rig.log.recent("Basement").last();
    QCOMPARE(l_entry.values.value("message"), QString("secret"));
    QCOMPARE(l_entry.values.value("ooc_name"), QString("Anna"));
    QVERIFY(l_entry.values.value("args").startsWith("name"));
    QVERIFY(!l_entry.values.value("args").contains("password"));
}

void tst_Chat::aCommandPacketRunsLikeATypedCommand()
{
    Rig l_rig;
    // Empty values are the extra spaces of a typed line.
    l_rig.send("CMD", {"some[one]", "BanInfo", "1", "", "hdid"});
    QCOMPARE(l_rig.player(0).oocName(), QString("someone"));
    // A value can have spaces.
    l_rig.send("CMD", {"someone", "charcurse", "3", "Miles Edgeworth"});
    QCOMPARE(l_rig.commands_run, QStringList({"baninfo|1,hdid", "charcurse|3,Miles Edgeworth"}));

    l_rig.got(0);
    l_rig.send("CML");
    const QStringList l_got = l_rig.got(0);
    QCOMPARE(l_got.size(), 1);
    QVERIFY(l_got.first().startsWith("CML|") && l_got.first().contains("baninfo"));
}

void tst_Chat::aCommandPacketKeepsToTheRulesOfTheChat()
{
    Rig l_rig;
    l_rig.send("CMD", {"someone", "pm", QString(l_rig.settings.maximum_characters(), 'a')});
    l_rig.send("CMD", {"[]", "help"});
    l_rig.send("CMD", {"someone", ""});
    QVERIFY(l_rig.commands_run.isEmpty());

    l_rig.refused = {permission::ooc_chat};
    l_rig.got(0);
    l_rig.send("CMD", {"someone", "pm", "3", "hi"});
    QVERIFY(l_rig.commands_run.isEmpty());
    QCOMPARE(l_rig.got(0), QStringList(l_rig.fromServer("You are OOC muted, and cannot speak.")));
    l_rig.send("CMD", {"someone", "login"});
    QCOMPARE(l_rig.commands_run, QStringList("login|"));

    // A password that starts with a slash is no command, and stays as it is.
    l_rig.person(0).is_in_login_prompt = true;
    l_rig.send("CMD", {"someone", "Hunter2", "", "x"});
    QCOMPARE(l_rig.authenticator->asked, QList<QStringList>{{"/Hunter2  x"}});
    QCOMPARE(l_rig.commands_run.size(), 1);
}

void tst_Chat::casingPreferencesNeedFiveNumbers()
{
    Rig l_rig;
    l_rig.send("SETCASE", {"", "", "1", "0", "1", "0", "1"});
    QCOMPARE(l_rig.person(0).casing_preferences, QList<bool>({true, false, true, false, true}));
    l_rig.send("SETCASE", {"", "", "0", "yes", "1", "0", "1"});
    QCOMPARE(l_rig.person(0).casing_preferences, QList<bool>({true, false, true, false, true}));
}

void tst_Chat::caseAnnouncementAlertsMatchingClients()
{
    Rig l_rig;
    l_rig.player(0).setCharacter("Phoenix");
    // Bob wants to hear of everything.
    l_rig.person(1).casing_preferences = {true, true, true, true, true};
    l_rig.send("CASEA", {"My Case", "1", "0", "0", "0", "0"});
    // The needs echo as sent, with the undocumented seventh field.
    QCOMPARE(l_rig.got(1), QStringList("CASEA|=== Case Announcement ===\r\nPhoenix needs defense attorney for My Case!|1|0|0|0|0|1"));

    // An untitled case is announced as "a case", named by the OOC name.
    l_rig.player(0).setOocName("Nick");
    l_rig.send("CASEA", {"", "0", "1", "1", "0", "0"});
    QCOMPARE(l_rig.got(1), QStringList("CASEA|=== Case Announcement ===\r\nNick needs prosecutor, judge for a case!|0|1|1|0|0|1"));
}

void tst_Chat::caseAnnouncementNeedsAValidRole()
{
    Rig l_rig;
    l_rig.person(1).casing_preferences = {true, true, true, true, true};
    l_rig.send("CASEA", {"My Case", "0", "0", "0", "0", "0"});
    l_rig.send("CASEA", {"My Case", "1", "yes", "0", "0", "0"});
    QVERIFY(l_rig.got(1).isEmpty());
}

}
}

QTEST_MAIN(tests::unittests::tst_Chat)

#include "tst_chat.moc"
