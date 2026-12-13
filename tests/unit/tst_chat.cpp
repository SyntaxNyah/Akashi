// AI-generated: written by Claude.
#include "packets/chat.h"
#include "packets/packet_registry.h"
#include "testtools/fake_packet_context.h"

#include <QRegularExpression>
#include <QTest>

namespace tests {
namespace unittests {

using namespace akashi;

class tst_Chat : public QObject
{
    Q_OBJECT

  private Q_SLOTS:
    void initTestCase();

    void oocSanitizesTheName();
    void oocRefusesMutedEmptyAndImpersonation();
    void oocPasswordGoesToTheLoginPrompt();
    void oocSlashRunsACommand();
    void oocBroadcastsPlainMessages();
    void oocOversizedMessageDropsQuietly();
    void oocCommandsAreNoChat();
    void oocCommandsGoThroughTheFilters();
    void aCommandPacketRunsLikeATypedCommand();
    void aCommandPacketKeepsToTheRulesOfTheChat();
    void evidenceChangesReachTheAction();
    void casingPreferencesNeedFiveNumbers();
    void caseAnnouncementAlertsMatchingClients();
    void caseAnnouncementNeedsAValidRole();

  private:
    // Runs a packet the way the dispatcher does: resolve, decode, handle.
    void run(const Packet &f_packet, FakeContext &f_context);

    PacketRegistry m_handlers;
};

void tst_Chat::initTestCase()
{
    registerChatPackets(m_handlers);
}

void tst_Chat::run(const Packet &f_packet, FakeContext &f_context)
{
    const auto l_spec = m_handlers.spec(f_packet.header());
    QVERIFY(l_spec.has_value());
    m_handlers.handler(f_packet.header())->handle(f_packet, f_context);
}

void tst_Chat::oocSanitizesTheName()
{
    FakeContext l_context;
    run(Packet("CT", {"na[m]e#$%&{}", "hello"}), l_context);

    // Brackets, braces and escape characters leave the name.
    QCOMPARE(l_context.ooc_name, QString("name"));
    QCOMPARE(l_context.ooc_broadcasts, QStringList({"hello"}));
}

void tst_Chat::oocRefusesMutedEmptyAndImpersonation()
{
    FakeContext l_muted;
    l_muted.ooc_chat_allowed = false;
    run(Packet("CT", {"someone", "hello"}), l_muted);
    QVERIFY(l_muted.ooc_broadcasts.isEmpty());
    QCOMPARE(l_muted.calls, QStringList({"message:You are OOC muted, and cannot speak."}));

    // A refused name never commits: no session state, no rename, and so
    // no player update for a rejected packet.
    FakeContext l_nameless;
    run(Packet("CT", {"[]", "hello"}), l_nameless);
    QVERIFY(l_nameless.ooc_broadcasts.isEmpty());
    QVERIFY(!l_nameless.calls.contains("setOocName"));

    FakeContext l_impersonator;
    run(Packet("CT", {l_impersonator.serverNickname(), "hello"}), l_impersonator);
    QVERIFY(l_impersonator.ooc_broadcasts.isEmpty());
    QVERIFY(!l_impersonator.calls.contains("setOocName"));

    FakeContext l_longname;
    run(Packet("CT", {QString(31, 'a'), "hello"}), l_longname);
    QVERIFY(l_longname.ooc_broadcasts.isEmpty());
    QVERIFY(l_longname.calls.last().startsWith("message:Your name is too long!"));
    QVERIFY(!l_longname.calls.contains("setOocName"));
    QVERIFY(l_longname.ooc_name.isEmpty());
}

void tst_Chat::oocPasswordGoesToTheLoginPrompt()
{
    FakeContext l_context;
    l_context.in_login_prompt = true;
    run(Packet("CT", {"someone", "hunter2"}), l_context);

    QCOMPARE(l_context.login_attempts, QStringList({"hunter2"}));
    QVERIFY(l_context.ooc_broadcasts.isEmpty());
    QVERIFY(l_context.commands_run.isEmpty());
}

void tst_Chat::oocSlashRunsACommand()
{
    FakeContext l_context;
    run(Packet("CT", {"someone", "/BanInfo 1  hdid"}), l_context);

    // The command name is lowercased and the extra spaces collapse.
    QCOMPARE(l_context.commands_run, QStringList({"baninfo|1,hdid"}));
    QVERIFY(l_context.ooc_broadcasts.isEmpty());
}

void tst_Chat::oocBroadcastsPlainMessages()
{
    FakeContext l_context;
    run(Packet("CT", {"someone", "an ordinary chat line"}), l_context);
    QCOMPARE(l_context.ooc_broadcasts, QStringList({"an ordinary chat line"}));

    FakeContext l_empty;
    run(Packet("CT", {"someone", ""}), l_empty);
    QVERIFY(l_empty.ooc_broadcasts.isEmpty());
}

void tst_Chat::oocOversizedMessageDropsQuietly()
{
    // The length check runs before the filters, the rules and the broadcast.
    FakeContext l_context;
    run(Packet("CT", {"someone", QString(l_context.max_message_length + 1, 'a')}), l_context);
    QVERIFY(l_context.ooc_broadcasts.isEmpty());
    QCOMPARE(l_context.calls, QStringList({"setOocName"}));
}

void tst_Chat::oocCommandsAreNoChat()
{
    // Commands are not chat lines; the rule never sees them.
    FakeContext l_command;
    l_command.before_rule_block = "The gallery is silent.";
    run(Packet("CT", {"someone", "/help"}), l_command);
    QCOMPARE(l_command.commands_run, QStringList({"help|"}));
    QVERIFY(!l_command.calls.contains("checkBeforeRule:ooc_message_sent"));

    // A command that will fail (nobody registered it) is still a command;
    // the dispatcher answers it, the ooc rule never fires, nothing echoes.
    FakeContext l_unknown;
    l_unknown.before_rule_block = "The gallery is silent.";
    run(Packet("CT", {"someone", "/notacommand argument"}), l_unknown);
    QCOMPARE(l_unknown.commands_run, QStringList({"notacommand|argument"}));
    QVERIFY(!l_unknown.calls.contains("checkBeforeRule:ooc_message_sent"));
    QVERIFY(!l_unknown.calls.contains("runAfterRule:ooc_message_sent"));
    QVERIFY(l_unknown.ooc_broadcasts.isEmpty());
}

void tst_Chat::oocCommandsGoThroughTheFilters()
{
    // They can carry chat, like /g. Plain chat is filtered by OocChatActions.
    akashi::TextFilterRegistry l_registry;
    l_registry.registerFilter(
        "word-filter", 100, [](const QString &f_text) -> std::optional<QString> {
            static const QRegularExpression s_bad("bad", QRegularExpression::CaseInsensitiveOption);
            QString l_result = f_text;
            l_result.replace(s_bad, QStringLiteral("❌"));
            return l_result; }, true, "test", {akashi::TextChannel::Ic, akashi::TextChannel::Ooc});
    // Sanction filters stay IC-only and must never touch OOC.
    l_registry.registerFilter(
        "gimped", 200, [](const QString &) -> std::optional<QString> { return QStringLiteral("I am a heinous criminal."); }, false, "test");

    FakeContext l_context;
    l_context.text_filter_registry = &l_registry;
    l_context.active_filter_ids = {"gimped"};
    run(Packet("CT", {"someone", "/g a Bad word"}), l_context);

    QCOMPARE(l_context.commands_run, QStringList({"g|a,❌,word"}));

    // One that takes the text away takes the command.
    l_registry.registerFilter("silence", 300, [](const QString &) -> std::optional<QString> { return std::nullopt; }, true, "test", {akashi::TextChannel::Ooc});
    run(Packet("CT", {"someone", "/g again"}), l_context);
    QCOMPARE(l_context.commands_run.size(), 1);
}

void tst_Chat::aCommandPacketRunsLikeATypedCommand()
{
    FakeContext l_context;
    // Empty values are the extra spaces of a typed line.
    run(Packet("CMD", {"some[one]", "BanInfo", "1", "", "hdid"}), l_context);
    QCOMPARE(l_context.commands_run, QStringList({"baninfo|1,hdid"}));
    QCOMPARE(l_context.ooc_name, QString("someone"));

    // A value can have spaces.
    FakeContext l_spaces;
    run(Packet("CMD", {"someone", "charcurse", "3", "Miles Edgeworth"}), l_spaces);
    QCOMPARE(l_spaces.commands_run, QStringList({"charcurse|3,Miles Edgeworth"}));

    FakeContext l_list;
    run(Packet("CML"), l_list);
    QCOMPARE(l_list.calls, QStringList({"sendCommandList"}));
}

void tst_Chat::aCommandPacketKeepsToTheRulesOfTheChat()
{
    FakeContext l_muted;
    l_muted.ooc_chat_allowed = false;
    run(Packet("CMD", {"someone", "pm", "3", "hi"}), l_muted);
    QVERIFY(l_muted.commands_run.isEmpty());
    QCOMPARE(l_muted.calls, QStringList({"message:You are OOC muted, and cannot speak."}));
    run(Packet("CMD", {"someone", "login"}), l_muted);
    QCOMPARE(l_muted.commands_run, QStringList({"login|"}));

    // A password that starts with a slash is no command, and stays as it is.
    FakeContext l_prompt;
    l_prompt.in_login_prompt = true;
    run(Packet("CMD", {"someone", "Hunter2", "", "x"}), l_prompt);
    QCOMPARE(l_prompt.login_attempts, QStringList({"/Hunter2  x"}));
    QVERIFY(l_prompt.commands_run.isEmpty());

    FakeContext l_long;
    run(Packet("CMD", {"someone", "pm", QString(l_long.max_message_length, 'a')}), l_long);
    run(Packet("CMD", {"[]", "help"}), l_long);
    run(Packet("CMD", {"someone", ""}), l_long);
    QVERIFY(l_long.commands_run.isEmpty());
}

void tst_Chat::evidenceChangesReachTheAction()
{
    // What is not a number must not become the first piece of evidence.
    FakeContext l_context;
    run(Packet("DE", {"1"}), l_context);
    run(Packet("DE", {"first"}), l_context);
    run(Packet("EE", {"1", "Knife", "<owner=def>\nSharp.", "knife.png"}), l_context);
    run(Packet("EE", {"first", "Knife", "Sharp.", "knife.png"}), l_context);
    QCOMPARE(l_context.calls, QStringList({"removeEvidence:1", "removeEvidence:-1", "editEvidence:1|Knife|<owner=def>\nSharp.|knife.png", "editEvidence:-1|Knife|Sharp.|knife.png"}));
}

void tst_Chat::casingPreferencesNeedFiveNumbers()
{
    FakeContext l_context;
    run(Packet("SETCASE", {"", "", "1", "0", "1", "0", "1"}), l_context);
    QCOMPARE(l_context.casing_preferences, QList<bool>({true, false, true, false, true}));

    FakeContext l_garbage;
    run(Packet("SETCASE", {"", "", "1", "yes", "1", "0", "1"}), l_garbage);
    QVERIFY(l_garbage.casing_preferences.isEmpty());
    QVERIFY(l_garbage.calls.isEmpty());
}

void tst_Chat::caseAnnouncementAlertsMatchingClients()
{
    FakeContext l_context;
    run(Packet("CASEA", {"My Case", "1", "0", "0", "0", "0"}), l_context);

    QCOMPARE(l_context.case_alerts.size(), 1);
    QCOMPARE(l_context.case_alert_needs, QList<bool>({true, false, false, false, false}));
    const QStringList l_fields = l_context.case_alerts.first().fields();
    QCOMPARE(l_fields.first(), QString("=== Case Announcement ===\r\nPhoenix needs defense attorney for My Case!"));
    // The needs echo as sent, with the undocumented seventh field.
    QCOMPARE(l_fields.mid(1), QStringList({"1", "0", "0", "0", "0", "1"}));

    // An untitled case is announced as "a case", named by the OOC name.
    FakeContext l_untitled;
    l_untitled.ooc_name = "Nick";
    run(Packet("CASEA", {"", "0", "1", "1", "0", "0"}), l_untitled);
    QCOMPARE(l_untitled.case_alerts.first().field(0), QString("=== Case Announcement ===\r\nNick needs prosecutor, judge for a case!"));
}

void tst_Chat::caseAnnouncementNeedsAValidRole()
{
    FakeContext l_no_roles;
    run(Packet("CASEA", {"My Case", "0", "0", "0", "0", "0"}), l_no_roles);
    QVERIFY(l_no_roles.case_alerts.isEmpty());

    FakeContext l_garbage;
    run(Packet("CASEA", {"My Case", "1", "yes", "0", "0", "0"}), l_garbage);
    QVERIFY(l_garbage.case_alerts.isEmpty());
}

}
}

QTEST_GUILESS_MAIN(tests::unittests::tst_Chat)

#include "tst_chat.moc"
