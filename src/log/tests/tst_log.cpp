// AI-generated: written by Claude.
#include "log/log.h"
#include "log/text_log_writer.h"

#include <QDate>
#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>

#include <atomic>

using namespace akashi;

// Counts what it is asked to do, and where it ends.
struct Seen
{
    std::atomic<int> written = 0;
    std::atomic<int> flushed = 0;
    std::atomic<int> tidied = 0;
    std::atomic<QThread *> destroyed_on = nullptr;
};

class CountingWriter : public LogWriter
{
  public:
    explicit CountingWriter(Seen *f_seen, int f_delay_ms = 0) :
        m_seen(f_seen),
        m_delay_ms(f_delay_ms) {}
    ~CountingWriter() override { m_seen->destroyed_on = QThread::currentThread(); }
    QString writerId() const override { return QStringLiteral("counting"); }
    void write(const LogEntry &) override
    {
        QThread::msleep(m_delay_ms);
        ++m_seen->written;
    }
    void flush() override { ++m_seen->flushed; }
    void maintenance() override { ++m_seen->tidied; }

  private:
    Seen *m_seen;
    int m_delay_ms;
};

static LogEntry entry(const QString &f_group, const QString &f_text)
{
    return {0, "note", f_group, {{"text", f_text}}};
}

class tst_Log : public QObject
{
    Q_OBJECT

  private Q_SLOTS:
    void remembersTheLatestOfEachGroup();
    void fillsInTemplates_data();
    void fillsInTemplates();
    void writesEverythingBeforeItEnds();
    void stopsAtAnyMoment();
    void aRemovedWriterGetsWhatCameBefore();
    void maintenanceRuns();
    void writesOneFileOrOneForEachGroup();
    void groupNamesStayInTheFolder();
    void warnsOnceWhileTheFolderIsMissing();
    void oldFilesMoveToTheArchive();
};

void tst_Log::remembersTheLatestOfEachGroup()
{
    Log l_log(2);
    for (const char *l_text : {"1", "2", "3"}) {
        l_log.add(entry("a", l_text));
    }
    l_log.add(entry("b", "4"));
    QCOMPARE(l_log.recent("a").size(), 2);
    QCOMPARE(l_log.recent("a").first().values.value("text"), QString("2"));
    QCOMPARE(l_log.recent("a", 1).first().values.value("text"), QString("3"));
    QCOMPARE(l_log.recent("b", 10).size(), 1);
    QVERIFY(l_log.recent("a").first().timestamp > 0);
    QVERIFY(l_log.recent("c").isEmpty());

    Log l_forgetful(0);
    l_forgetful.add(entry("a", "1"));
    QVERIFY(l_forgetful.recent("a").isEmpty());
}

void tst_Log::fillsInTemplates_data()
{
    QTest::addColumn<QString>("text_template");
    QTest::addColumn<QString>("value");
    QTest::addColumn<QString>("line");
    QTest::newRow("value") << "<{text}>" << "hi" << "<hi>";
    QTest::newRow("twice") << "{text}{text}" << "a" << "aa";
    QTest::newRow("unknown name") << "{who}: {text}" << "hi" << "{who}: hi";
    QTest::newRow("no placeholder") << "x" << "hi" << "x";
    QTest::newRow("a value with a placeholder in it") << "{text}" << "{text}{timestamp}" << "{text}{timestamp}";
    QTest::newRow("line breaks") << "{text}." << "a\nb\r\nc" + QString(QChar(0x2028)) << "a\\nb\\r\\nc\\n.";
}

void tst_Log::fillsInTemplates()
{
    QFETCH(QString, text_template);
    QFETCH(QString, value);
    QFETCH(QString, line);
    Log l_log;
    QCOMPARE(l_log.format(entry("a", value)), QString());
    l_log.setTemplate("note", text_template);
    QCOMPARE(l_log.format(entry("a", value)), line);
}

void tst_Log::writesEverythingBeforeItEnds()
{
    Seen l_seen;
    {
        Log l_log;
        l_log.addWriter(std::make_shared<CountingWriter>(&l_seen, 1));
        for (int i = 0; i < 50; i++) {
            l_log.add(entry("a", "x"));
        }
    }
    QCOMPARE(l_seen.written.load(), 50);
    QVERIFY(l_seen.flushed > 0);
    QVERIFY(l_seen.destroyed_on.load());
    QVERIFY(l_seen.destroyed_on.load() != QThread::currentThread());
}

void tst_Log::stopsAtAnyMoment()
{
    // The thread can be anywhere between two rounds when the end comes.
    for (int i = 0; i < 300; i++) {
        Log l_log;
        if (i % 3 == 0) {
            l_log.add(entry("a", "x"));
        }
        if (i % 3 == 1) {
            QThread::yieldCurrentThread();
        }
    }
}

void tst_Log::aRemovedWriterGetsWhatCameBefore()
{
    Log l_log;
    for (int i = 0; i < 30; i++) {
        Seen l_seen;
        QVERIFY(l_log.addWriter(std::make_shared<CountingWriter>(&l_seen, 1), "owner"));
        l_log.add(entry("a", "x"));
        l_log.add(entry("a", "y"));
        l_log.unregisterAll("owner");
        QCOMPARE(l_seen.written.load(), 2);
        QVERIFY(l_seen.destroyed_on.load() != QThread::currentThread());
        l_log.add(entry("a", "z"));
        QCOMPARE(l_seen.written.load(), 2);
        // Nothing may be left for the next writer.
        Seen l_drain;
        l_log.addWriter(std::make_shared<CountingWriter>(&l_drain), "drain");
        l_log.unregisterAll("drain");
    }
}

void tst_Log::maintenanceRuns()
{
    Seen l_seen;
    Log l_log;
    l_log.addWriter(std::make_shared<CountingWriter>(&l_seen));
    for (int i = 1; i <= 50; i++) {
        l_log.runMaintenance();
        QTRY_COMPARE(l_seen.tidied.load(), i);
    }
}

static QString contents(const QString &f_path)
{
    QFile l_file(f_path);
    return l_file.open(QIODevice::ReadOnly | QIODevice::Text) ? QString::fromUtf8(l_file.readAll()) : QStringLiteral("no file");
}

void tst_Log::writesOneFileOrOneForEachGroup()
{
    QTemporaryDir l_dir;
    const QString l_folder = l_dir.filePath("logs");
    const QString l_day = QDate::currentDate().toString("yyyy-MM-dd") + ".log";
    Log l_log;
    l_log.setTemplate("note", "{text}");
    TextLogWriter l_writer(&l_log, TextLogWriter::Mode::Off, l_folder);
    l_writer.write(entry("Hall 1", "nobody"));
    QVERIFY(!QDir(l_folder).exists());
    l_writer.setMode(TextLogWriter::Mode::OneFile);
    l_writer.write(entry("Hall 1", QString::fromUtf8("漢")));
    l_writer.write(entry("Hall 2", "two"));
    QCOMPARE(contents(l_folder + "/" + l_day), QString::fromUtf8("漢\ntwo\n"));
    l_writer.setMode(TextLogWriter::Mode::FilePerGroup);
    l_writer.write(entry("Hall 1", "three"));
    QCOMPARE(contents(l_folder + "/Hall_1_" + l_day), QString("three\n"));

    l_writer.setMode(TextLogWriter::Mode::Off);
    l_writer.writeReport("modcall", "Hall 1", {entry("Hall 1", "a"), entry("Hall 1", "b")});
    const QStringList l_reports = QDir(l_folder + "/modcall").entryList({"report_Hall_1_*.log"});
    QCOMPARE(l_reports.size(), 1);
    QCOMPARE(contents(l_folder + "/modcall/" + l_reports.first()), QString("a\nb\n"));
}

void tst_Log::groupNamesStayInTheFolder()
{
    QTemporaryDir l_dir;
    const QString l_folder = l_dir.filePath("logs");
    Log l_log;
    l_log.setTemplate("note", "{text}");
    TextLogWriter l_writer(&l_log, TextLogWriter::Mode::FilePerGroup, l_folder);
    l_writer.write(entry("../../out", "x"));
    QCOMPARE(QDir(l_folder).entryList({"*.log"}).size(), 1);
    QVERIFY(QDir(l_folder).entryList({"*.log"}).first().startsWith("______out_"));
}

void tst_Log::warnsOnceWhileTheFolderIsMissing()
{
    QTemporaryDir l_dir;
    const QString l_folder = l_dir.filePath("logs");
    // A file with the name of the folder is in the way.
    QFile l_blocker(l_folder);
    QVERIFY(l_blocker.open(QIODevice::WriteOnly));
    l_blocker.close();

    Log l_log;
    l_log.setTemplate("note", "{text}");
    TextLogWriter l_writer(&l_log, TextLogWriter::Mode::OneFile, l_folder);
    QTest::failOnWarning(QRegularExpression(".*"));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("TextLogWriter: cannot write"));
    l_writer.write(entry("a", "1"));
    l_writer.write(entry("a", "2"));
    QVERIFY(l_blocker.remove());
    QTest::ignoreMessage(QtInfoMsg, QRegularExpression("TextLogWriter: writing resumed"));
    l_writer.write(entry("a", "3"));
    // The folder can go away while the program runs.
    QVERIFY(QDir(l_folder).removeRecursively());
    l_writer.write(entry("a", "4"));
    QCOMPARE(QDir(l_folder).entryList({"*.log"}).size(), 1);
}

void tst_Log::oldFilesMoveToTheArchive()
{
    QTemporaryDir l_dir;
    const QString l_today = QDate::currentDate().toString("yyyy-MM-dd");
    for (const QString &l_name : {QString("2020-01-02.log"), QString("Hall_2020-01-02.log"), l_today + ".log", QString("notes.log"), QString("2020-99-99.log")}) {
        QFile l_file(l_dir.filePath(l_name));
        QVERIFY(l_file.open(QIODevice::WriteOnly));
    }
    Log l_log;
    TextLogWriter l_writer(&l_log, TextLogWriter::Mode::OneFile, l_dir.path());
    l_writer.maintenance();
    QCOMPARE(QDir(l_dir.filePath("archive")).entryList(QDir::Files).size(), 2);
    QCOMPARE(QDir(l_dir.path()).entryList(QDir::Files).size(), 3);
}

QTEST_GUILESS_MAIN(tst_Log)
#include "tst_log.moc"
