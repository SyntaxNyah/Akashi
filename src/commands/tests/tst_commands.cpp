// AI-generated: written by Claude.
#include "akashi/command_spec.h"
#include "commands/command_registry.h"

#include <QRegularExpression>
#include <QTest>

using namespace akashi;

// What another program would do: its own kind of call.
class TestCall : public CommandCall
{
  public:
    TestCall(const QString &f_line, const QStringList &f_permissions = {}) :
        CommandCall(f_line.section(' ', 0, 0), f_line.section(' ', 1).split(' ', Qt::SkipEmptyParts)),
        permissions(f_permissions)
    {}
    void reply(const QString &f_message) override { replies.append(f_message); }
    bool canPerform(const QString &f_permission) const override { return permissions.contains(f_permission); }

    QStringList permissions;
    QStringList replies;
    QVariantMap seen;
};

class tst_Commands : public QObject
{
    Q_OBJECT

  private Q_SLOTS:
    void init();
    void readsArguments_data();
    void readsArguments();
    void saysWhatIsWrong_data();
    void saysWhatIsWrong();
    void permissionsComeFirst();
    void variantsDescribeTheirArguments();
    void commandsWithoutADescriptionStillWork();
    void refusesArgumentsThatMakeNoSense_data();
    void refusesArgumentsThatMakeNoSense();
    void ownTypes();
    void hidesSecrets();
    void helpDescribesEverything();
    void handlersCanTakeEitherClass();
    void aCommandCanRemoveItself();

  private:
    CommandRegistry *m_commands = nullptr;
};

void tst_Commands::init()
{
    delete m_commands;
    m_commands = new CommandRegistry;
    const auto l_see = [](TestCall &f_call, const QStringList &f_names) {
        for (const QString &l_name : f_names) {
            if (f_call.has(l_name)) {
                f_call.seen.insert(l_name, f_call.value(l_name));
            }
        }
    };
    m_commands->registerCommand({.name = "Roll", .aliases = {"r"}, .description = "Rolls dice.", .arguments = {Argument::number("sides").between(1, 100).defaultsTo(6), Argument::number("dice").atLeast(1).orNothing()}},
                                [l_see](TestCall &f_call) { l_see(f_call, {"sides", "dice"}); });
    m_commands->registerCommand({.name = "set", .arguments = {Argument::choice("mode", {"cm", "mod", "hidden_cm"}), Argument::yesNo("loud"), Argument::duration("time")}},
                                [l_see](TestCall &f_call) { l_see(f_call, {"mode", "loud", "time"}); });
    m_commands->registerCommand({.name = "say", .permissions = {"speak"}, .arguments = {Argument::text("who"), Argument::rest("message")}},
                                [l_see](TestCall &f_call) { l_see(f_call, {"who", "message"}); });
    m_commands->registerCommand({.name = "seat", .arguments = {Argument::number("seats").separatedBy(","), Argument::rest("names").separatedBy(",").orNothing()}},
                                [l_see](TestCall &f_call) { l_see(f_call, {"seats", "names"}); });
    m_commands->registerCommand({.name = "sum", .arguments = {Argument::number("numbers").separatedBy(" ")}},
                                [l_see](TestCall &f_call) { l_see(f_call, {"numbers"}); });
}

void tst_Commands::readsArguments_data()
{
    QTest::addColumn<QString>("line");
    QTest::addColumn<QVariantMap>("values");
    QTest::newRow("default") << "roll" << QVariantMap{{"sides", 6}};
    QTest::newRow("alias and case") << "R 20" << QVariantMap{{"sides", 20}};
    QTest::newRow("both") << "roll 100 3" << QVariantMap{{"sides", 100}, {"dice", 3}};
    QTest::newRow("choice") << "set CM off 1h30m" << QVariantMap{{"mode", "cm"}, {"loud", false}, {"time", qint64(5400)}};
    QTest::newRow("choice without its _") << "set HiddenCM 0 1s" << QVariantMap{{"mode", "hidden_cm"}, {"loud", false}, {"time", qint64(1)}};
    QTest::newRow("yes") << "set mod YES 5s" << QVariantMap{{"mode", "mod"}, {"loud", true}, {"time", qint64(5)}};
    QTest::newRow("rest") << "say Phoenix I object to that" << QVariantMap{{"who", "Phoenix"}, {"message", "I object to that"}};
    QTest::newRow("several with commas") << "seat 4,7, Miles Edgeworth, Maya" << QVariantMap{{"seats", QVariantList{4, 7}}, {"names", QVariantList{"Miles Edgeworth", "Maya"}}};
    QTest::newRow("one of several") << "seat 4" << QVariantMap{{"seats", QVariantList{4}}};
    QTest::newRow("several with spaces") << "sum 1 2 3" << QVariantMap{{"numbers", QVariantList{1, 2, 3}}};
}

void tst_Commands::readsArguments()
{
    QFETCH(QString, line);
    QFETCH(QVariantMap, values);
    TestCall l_call(line, {"speak"});
    QVERIFY(m_commands->run(l_call));
    QCOMPARE(l_call.seen, values);
    QVERIFY(l_call.replies.isEmpty());
}

void tst_Commands::saysWhatIsWrong_data()
{
    QTest::addColumn<QString>("line");
    QTest::addColumn<QString>("message");
    const QString l_syntax = "\nThe expected syntax for this command is:\n";
    QTest::newRow("unknown") << "nope" << "Invalid command.";
    QTest::newRow("too small") << "roll 0" << "\"0\" does not fit: sides has to be a whole number from 1 to 100.";
    QTest::newRow("too big for a number") << "roll 99999999999" << "\"99999999999\" does not fit: sides has to be a whole number from 1 to 100.";
    QTest::newRow("no number") << "roll 6 many" << "\"many\" does not fit: dice has to be a whole number, 1 or more.";
    QTest::newRow("too many") << "roll 6 1 1" << "Too many arguments." + l_syntax + "/Roll [sides] [dice]";
    QTest::newRow("missing") << "set nonsense" << "The loud is missing." + l_syntax + "/set <cm|mod|hidden_cm> <loud> <time>";
    QTest::newRow("choice") << "set x yes 1d" << "\"x\" does not fit: mode has to be one of these: cm, mod, hidden_cm.";
    QTest::newRow("yes or no") << "set cm maybe 1d" << "\"maybe\" does not fit: loud has to be yes or no.";
    QTest::newRow("time") << "set cm yes soon" << "\"soon\" does not fit: time has to be a time span like 1d12h or 30m.";
    QTest::newRow("one of several") << "seat 4,x" << "\"x\" does not fit: seats has to be a whole number.";
    QTest::newRow("several that are none") << "seat ,," << "The seats is missing.";
    QTest::newRow("several missing") << "seat" << "The seats is missing." + l_syntax + "/seat <seats,...> [names,...]";
    QTest::newRow("nothing left for the rest") << "say Phoenix" << "The message is missing." + l_syntax + "/say <who> <message>";
}

void tst_Commands::saysWhatIsWrong()
{
    QFETCH(QString, line);
    QFETCH(QString, message);
    TestCall l_call(line, {"speak"});
    QVERIFY(!m_commands->run(l_call));
    QCOMPARE(l_call.replies, QStringList{message});
    QVERIFY(l_call.seen.isEmpty());
}

void tst_Commands::permissionsComeFirst()
{
    // Nobody learns about a command they may not use.
    TestCall l_call("say");
    QVERIFY(!m_commands->run(l_call));
    QCOMPARE(l_call.replies, QStringList{"You do not have permission to use that command."});
}

void tst_Commands::variantsDescribeTheirArguments()
{
    int l_own = 0;
    QVERIFY(m_commands->registerCommand({.name = "role", .variants = {{.id = "own", .max_args = 0, .usage = "/role", .handler = [&](CommandCall &) { l_own++; }}, {.id = "other", .permissions = {"mod"}, .handler = [](TestCall &f_call) { f_call.seen.insert("who", f_call.text("who")); }, .arguments = {Argument::text("who")}}}},
                                        "core"));
    QVERIFY(m_commands->registerVariant("role", {.id = "give", .handler = [](TestCall &f_call) { f_call.seen.insert("level", f_call.number("level")); }, .arguments = {Argument::text("who"), Argument::number("level")}}));
    QCOMPARE(m_commands->spec("role")->usage, QString("/role\n/role <who>"));

    TestCall l_first("role");
    QVERIFY(m_commands->run(l_first));
    QCOMPARE(l_own, 1);
    TestCall l_second("role Maya");
    QVERIFY(!m_commands->run(l_second));
    l_second.permissions = QStringList{"mod"};
    QVERIFY(m_commands->run(l_second));
    QCOMPARE(l_second.seen.value("who").toString(), QString("Maya"));
    TestCall l_third("role Maya 4");
    QVERIFY(m_commands->run(l_third));
    QCOMPARE(l_third.seen.value("level").toInt(), 4);
    TestCall l_wrong("role Maya four");
    QVERIFY(!m_commands->run(l_wrong));
    TestCall l_many("role a 1 c");
    QVERIFY(!m_commands->run(l_many));
}

void tst_Commands::commandsWithoutADescriptionStillWork()
{
    QStringList l_got;
    QVERIFY(m_commands->registerCommand({.name = "old", .min_args = 1, .usage = "/old <x>"}, [&](CommandCall &f_call) { l_got = f_call.arguments(); }));
    TestCall l_call("old a b c");
    QVERIFY(m_commands->run(l_call));
    QCOMPARE(l_got, QStringList({"a", "b", "c"}));
    TestCall l_short("old");
    QVERIFY(!m_commands->run(l_short));
    QCOMPARE(l_short.replies.first(), QString("Invalid command syntax.\nThe expected syntax for this command is:\n/old <x>"));
}

void tst_Commands::refusesArgumentsThatMakeNoSense_data()
{
    QTest::addColumn<QList<Argument>>("arguments");
    QTest::newRow("same name") << QList<Argument>{Argument::text("a"), Argument::text("a")};
    QTest::newRow("needed after one that may be left out") << QList<Argument>{Argument::text("a").orNothing(), Argument::text("b")};
    QTest::newRow("rest in the middle") << QList<Argument>{Argument::rest("a"), Argument::text("b")};
    QTest::newRow("unknown type") << QList<Argument>{Argument::of("player", "a")};
}

void tst_Commands::refusesArgumentsThatMakeNoSense()
{
    QFETCH(QList<Argument>, arguments);
    const auto l_handler = [](CommandCall &) {};
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Refused the command"));
    QVERIFY(!m_commands->registerCommand({.name = "bad", .arguments = arguments}, l_handler));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Refused the command"));
    QVERIFY(!m_commands->registerCommand({.name = "bad", .variants = {{.id = "one", .handler = l_handler, .arguments = arguments}}}, "core"));
    QVERIFY(!m_commands->contains("bad"));
}

void tst_Commands::ownTypes()
{
    const auto l_reader = [](const QString &f_text, CommandCall &f_call) -> ArgumentReading {
        if (f_text == "me") {
            return {f_call.commandName(), {}};
        }
        return {{}, "Nobody is called " + f_text + "."};
    };
    QVERIFY(m_commands->addArgumentType("player", "the name of a player", l_reader, "plugin"));
    QVERIFY(!m_commands->addArgumentType("player", "another", l_reader));
    QVERIFY(m_commands->registerCommand({.name = "poke", .arguments = {Argument::of("player", "target")}}, [](TestCall &f_call) { f_call.seen.insert("target", f_call.value("target")); }));
    TestCall l_call("poke me");
    QVERIFY(m_commands->run(l_call));
    QCOMPARE(l_call.seen.value("target").toString(), QString("poke"));
    TestCall l_wrong("poke you");
    QVERIFY(!m_commands->run(l_wrong));
    QCOMPARE(l_wrong.replies, QStringList{"Nobody is called you."});

    // The type leaves with the plugin that brought it.
    m_commands->unregisterAll("plugin");
    TestCall l_late("poke me");
    QVERIFY(!m_commands->run(l_late));
    QCOMPARE(l_late.replies, QStringList{"This command does not work right now."});
}

void tst_Commands::hidesSecrets()
{
    const auto l_handler = [](CommandCall &) {};
    m_commands->registerCommand({.name = "login", .arguments = {Argument::text("user"), Argument::text("password").secret()}}, l_handler);
    QCOMPARE(m_commands->withoutSecrets("LOGIN", {"a", "b", "c"}), QStringList({"a", "***", "***"}));
    QCOMPARE(m_commands->withoutSecrets("login", {"a"}), QStringList{"a"});
    QCOMPARE(m_commands->withoutSecrets("roll", {"a"}), QStringList{"a"});

    // Whatever form was meant, the password stays out.
    m_commands->registerCommand({.name = "pass", .variants = {{.id = "other", .handler = l_handler, .arguments = {Argument::text("user"), Argument::text("password").secret()}}, {.id = "own", .handler = l_handler, .arguments = {Argument::text("password").secret()}}}},
                                "core");
    QCOMPARE(m_commands->withoutSecrets("pass", {"a", "b", "c"}), QStringList({"***", "***", "***"}));
}

void tst_Commands::helpDescribesEverything()
{
    QCOMPARE(m_commands->help("r"), QString("/Roll [sides] [dice]\nRolls dice.\n  sides: a whole number from 1 to 100; 6 when left out\n  dice: a whole number, 1 or more; can be left out"));
    QCOMPARE(m_commands->help("nope"), QString());
}

static void plainFunction(TestCall &f_call)
{
    f_call.seen.insert("plain", true);
}

void tst_Commands::handlersCanTakeEitherClass()
{
    QVERIFY(m_commands->registerCommand({.name = "a"}, plainFunction));
    QVERIFY(m_commands->registerCommand({.name = "b"}, std::function<void(CommandCall &)>([](CommandCall &f_call) { f_call.reply("b"); })));
    TestCall l_a("a");
    QVERIFY(m_commands->run(l_a));
    QVERIFY(l_a.seen.contains("plain"));
    TestCall l_b("b");
    QVERIFY(m_commands->run(l_b));
    QCOMPARE(l_b.replies, QStringList{"b"});

    QVERIFY(!CommandHandler());
    QVERIFY(!CommandHandler(std::function<void(TestCall &)>()));
    QVERIFY(!CommandHandler(static_cast<void (*)(TestCall &)>(nullptr)));
    QVERIFY(CommandHandler([](TestCall &) {}));
}

void tst_Commands::aCommandCanRemoveItself()
{
    const QString l_kept = "still here";
    m_commands->registerCommand({.name = "stop"}, [this, l_kept](CommandCall &f_call) {
        m_commands->unregisterAll("plugin");
        f_call.reply(l_kept); }, "plugin");
    TestCall l_call("stop");
    QVERIFY(m_commands->run(l_call));
    QCOMPARE(l_call.replies, QStringList{l_kept});
    QVERIFY(!m_commands->contains("stop"));
}

QTEST_GUILESS_MAIN(tst_Commands)
#include "tst_commands.moc"
