// AI-generated: written by Claude.
// Plays a recorded conversation between several clients and a real server, and
// compares every packet that each of them gets, in order.
//
// recordings/conversation.txt holds both sides. A line with ">" is what a
// client does, the lines below it are what everybody gets because of it. Set
// AKASHI_RECORD_PACKETS=1 to write the answers again after a change that
// players are meant to notice, and look at the difference before committing it.

#include <QDir>
#include <QHash>
#include <QProcess>
#include <QRegularExpression>
#include <QSettings>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QWebSocket>
#include <QtTest>

class RecordedClient : public QObject
{
    Q_OBJECT

  public:
    explicit RecordedClient(int f_number)
    {
        // Different addresses, so that they are different people.
        m_address = QStringLiteral("10.0.0.%1").arg(f_number);
        connect(&m_socket, &QWebSocket::textMessageReceived, this, &RecordedClient::onText);
    }

    bool open(quint16 f_port)
    {
        QNetworkRequest l_request(QUrl(QStringLiteral("ws://127.0.0.1:%1").arg(f_port)));
        l_request.setRawHeader("x-real-ip", m_address.toUtf8());
        for (int i = 0; i < 50; ++i) {
            QSignalSpy l_connected(&m_socket, &QWebSocket::connected);
            m_socket.open(l_request);
            if (l_connected.wait(300)) {
                return true;
            }
            m_socket.abort();
            QTest::qWait(200);
        }
        return false;
    }

    void send(const QString &f_packet) { m_socket.sendTextMessage(f_packet); }
    void close() { m_socket.close(); }
    // Without a goodbye, like a network that fails.
    void breakOff() { m_socket.abort(); }
    bool isOpen() const { return m_socket.state() == QAbstractSocket::ConnectedState; }

    // Waits until the server has answered a keepalive. Everything it sent
    // before has arrived by then.
    bool catchUp()
    {
        if (!isOpen()) {
            return true;
        }
        m_caught_up = false;
        send(QStringLiteral("CH#0#%"));
        return QTest::qWaitFor([this] { return m_caught_up || !isOpen(); }, 10000);
    }

    QStringList takeAll() { return std::exchange(m_received, {}); }

  private:
    void onText(const QString &f_text)
    {
        const QStringList l_packets = f_text.split(QLatin1Char('%'), Qt::SkipEmptyParts);
        for (const QString &l_packet : l_packets) {
            // Somebody with several players gets it with a number in front.
            if (l_packet.endsWith(QStringLiteral("CHECK#"))) {
                m_caught_up = true;
                continue;
            }
            m_received.append(l_packet + QLatin1Char('%'));
        }
    }

    QWebSocket m_socket;
    QString m_address;
    QStringList m_received;
    bool m_caught_up = false;
};

class RecordingTest : public QObject
{
    Q_OBJECT

  private Q_SLOTS:
    void everybodyGetsTheSameAsBefore();

  private:
    void startServer();
    // Does what one ">" line says. False when it did not work.
    bool play(const QString &f_name, const QString &f_deed);
    // What everybody got since the last time, as lines of the recording.
    QStringList answers();

    QTemporaryDir m_folder;
    QProcess m_server;
    quint16 m_port = 0;
    QHash<QString, RecordedClient *> m_clients;
    QStringList m_names; // in the order in which they came
    QHash<QString, bool> m_was_open;
};

// What differs from one run to the next.
static QString withoutChangingParts(QString f_packet)
{
    static const QRegularExpression l_ipid(QStringLiteral("\\b[0-9a-f]{8}\\b"));
    static const QRegularExpression l_time(QStringLiteral("\\b\\d{1,2}:\\d{2}(:\\d{2})?\\b"));
    // Dates look different on every computer.
    static const QRegularExpression l_date(QStringLiteral("(Until|Date of ban|Ban lasts until): [^\n#]*"));
    f_packet.replace(l_date, QStringLiteral("\\1: <date>"));
    static const QRegularExpression l_ago(QStringLiteral("\\b\\d+ seconds? ago|\\bjust now"));
    f_packet.replace(l_ago, QStringLiteral("<a while ago>"));
    f_packet.replace(l_ipid, QStringLiteral("<ipid>"));
    f_packet.replace(l_time, QStringLiteral("<time>"));
    f_packet.replace(QLatin1Char('\r'), QStringLiteral("\\r"));
    return f_packet.replace(QLatin1Char('\n'), QStringLiteral("\\n"));
}

static bool copyFolder(const QString &f_from, const QString &f_to)
{
    if (!QDir().mkpath(f_to)) {
        return false;
    }
    const QFileInfoList l_entries = QDir(f_from).entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot);
    return std::all_of(l_entries.begin(), l_entries.end(), [&](const QFileInfo &f_entry) {
        const QString l_target = f_to + QLatin1Char('/') + f_entry.fileName();
        return f_entry.isDir() ? copyFolder(f_entry.filePath(), l_target) : QFile::copy(f_entry.filePath(), l_target);
    });
}

void RecordingTest::startServer()
{
    QVERIFY(m_folder.isValid());
    QVERIFY(copyFolder(QStringLiteral(AKASHI_FIXTURES_DIR "/config"), m_folder.filePath(QStringLiteral("config"))));
    // One entry each, so that nothing is picked at random, and a short music list.
    const QList<std::pair<QString, QByteArray>> l_files{
        {QStringLiteral("config/text/praise.txt"), "Be safe!"},
        {QStringLiteral("config/text/reprimands.txt"), "Shameful."},
        {QStringLiteral("config/music.json"), R"([{"category": "Trial", "songs": [{"name": "[AA] Trial.opus", "length": -1}, {"name": "[AJ] Trial.opus", "length": -1}]}])"}};
    for (const auto &[l_name, l_content] : l_files) {
        QFile l_file(m_folder.filePath(l_name));
        QVERIFY(l_file.open(QIODevice::WriteOnly));
        l_file.write(l_content);
    }
    QTcpServer l_probe;
    QVERIFY(l_probe.listen(QHostAddress::LocalHost, 0));
    m_port = l_probe.serverPort();
    l_probe.close();

    QSettings l_config(m_folder.filePath(QStringLiteral("config/config.ini")), QSettings::IniFormat);
    l_config.setValue(QStringLiteral("Options/port"), m_port);
    // The recording is played as fast as possible.
    l_config.setValue(QStringLiteral("Options/packet_rate_limit_soft"), 0);
    l_config.setValue(QStringLiteral("Options/packet_rate_limit_hard"), 0);
    l_config.setValue(QStringLiteral("Options/message_floodguard"), 0);
    l_config.setValue(QStringLiteral("Options/reconnect_grace"), 60);
    l_config.sync();
    QCOMPARE(l_config.status(), QSettings::NoError);

    m_server.setWorkingDirectory(m_folder.path());
    m_server.setProcessChannelMode(QProcess::MergedChannels);
    m_server.start(QStringLiteral(AKASHI_BINARY_PATH), QStringList());
    QVERIFY2(m_server.waitForStarted(10000), "akashi binary failed to start");
}

bool RecordingTest::play(const QString &f_name, const QString &f_deed)
{
    if (f_deed == QStringLiteral("connects")) {
        if (!m_names.contains(f_name)) {
            m_names.append(f_name);
        }
        delete m_clients.value(f_name);
        m_clients.insert(f_name, new RecordedClient(m_names.indexOf(f_name) + 1));
        m_was_open.insert(f_name, true);
        return m_clients.value(f_name)->open(m_port);
    }
    RecordedClient *l_client = m_clients.value(f_name);
    if (!l_client) {
        return false;
    }
    if (f_deed == QStringLiteral("leaves") || f_deed == QStringLiteral("loses the connection")) {
        f_deed == QStringLiteral("leaves") ? l_client->close() : l_client->breakOff();
        // The server hears of it on another connection than the keepalives.
        QTest::qWait(500);
        return true;
    }
    l_client->send(QString(f_deed).replace(QStringLiteral("\\n"), QStringLiteral("\n")));
    return l_client->catchUp();
}

QStringList RecordingTest::answers()
{
    QStringList l_lines;
    for (const QString &l_name : std::as_const(m_names)) {
        RecordedClient *l_client = m_clients.value(l_name);
        if (!l_client->catchUp()) {
            l_lines.append(QStringLiteral("  ") + l_name + QStringLiteral(": (no answer)"));
        }
        const QStringList l_packets = l_client->takeAll();
        for (const QString &l_packet : l_packets) {
            l_lines.append(QStringLiteral("  ") + l_name + QStringLiteral(": ") + withoutChangingParts(l_packet));
        }
        if (m_was_open.value(l_name) && !l_client->isOpen()) {
            l_lines.append(QStringLiteral("  ") + l_name + QStringLiteral(": (disconnected)"));
        }
        m_was_open.insert(l_name, l_client->isOpen());
    }
    return l_lines;
}

void RecordingTest::everybodyGetsTheSameAsBefore()
{
    QFile l_file(QStringLiteral(AKASHI_RECORDINGS_DIR "/conversation.txt"));
    QVERIFY(l_file.open(QIODevice::ReadOnly | QIODevice::Text));
    const QStringList l_expected = QString::fromUtf8(l_file.readAll()).split(QLatin1Char('\n'));
    l_file.close();
    startServer();
    if (QTest::currentTestFailed()) {
        return;
    }

    QStringList l_actual;
    for (const QString &l_line : l_expected) {
        if (!l_line.startsWith(QLatin1Char('>'))) {
            if (!l_line.startsWith(QStringLiteral("  "))) {
                l_actual.append(l_line); // a comment or an empty line
            }
            continue;
        }
        l_actual.append(l_line);
        const QString l_name = l_line.section(QLatin1Char(' '), 1, 1);
        if (!play(l_name, l_line.section(QLatin1Char(' '), 2))) {
            QFAIL(qPrintable(l_line + QStringLiteral(" got no answer, only\n") + answers().join(QLatin1Char('\n'))));
        }
        l_actual.append(answers());
    }
    qDeleteAll(m_clients);
    m_server.kill();
    m_server.waitForFinished(5000);

    if (qEnvironmentVariableIsSet("AKASHI_RECORD_PACKETS")) {
        QVERIFY(l_file.open(QIODevice::WriteOnly | QIODevice::Text));
        l_file.write(l_actual.join(QLatin1Char('\n')).toUtf8());
        return;
    }
    QString l_deed;
    for (int i = 0; i < qMax(l_actual.size(), l_expected.size()); ++i) {
        if (l_actual.value(i) != l_expected.value(i)) {
            QFAIL(qPrintable(QStringLiteral("line %1, after\n%2\nexpected %3\ngot      %4").arg(i + 1).arg(l_deed, l_expected.value(i), l_actual.value(i))));
        }
        if (l_expected.value(i).startsWith(QLatin1Char('>'))) {
            l_deed = l_expected.value(i);
        }
    }
}

QTEST_GUILESS_MAIN(RecordingTest)
#include "tst_recording.moc"
