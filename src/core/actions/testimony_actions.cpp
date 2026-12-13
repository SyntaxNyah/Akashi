#include "core/actions/testimony_actions.h"

#include "core/server_settings.h"
#include "protocol/ao2/judge.h"
#include "protocol/ao2/names.h"
#include "shared/files.h"
#include "world/area.h"

#include <QDir>
#include <QFile>
#include <QTextStream>

namespace akashi {

static const ActionKind CHANGE_TESTIMONY{.name = QStringLiteral("change_testimony")};
static const ActionKind REMOVE_STATEMENT{.name = QStringLiteral("remove_statement")};
static const ActionKind LOAD_TESTIMONY{.name = QStringLiteral("load_testimony")};

static const QString TESTIMONY_FOLDER = QStringLiteral("storage/testimony");
static const QString INVALID_NAME = QStringLiteral("Invalid testimony name. Use only letters, numbers, dashes and underscores.");

static QString testimonyPath(const QString &f_name) { return TESTIMONY_FOLDER + "/" + f_name + ".txt"; }

// The title does not count.
static int statementsIn(const TestimonyRecorder &f_recorder) { return std::max(f_recorder.statementCount() - 1, 0); }

TestimonyActions::TestimonyActions(Actions &f_actions, const ServerSettings &f_settings) :
    m_actions(f_actions),
    m_settings(f_settings)
{
    m_actions.add<TestimonyChange>(CHANGE_TESTIMONY, std::bind_front(&TestimonyActions::changeState, this));
    m_actions.add<StatementRemoval>(REMOVE_STATEMENT, std::bind_front(&TestimonyActions::removeStatement, this));
    m_actions.add<TestimonyFile>(LOAD_TESTIMONY, std::bind_front(&TestimonyActions::load, this));
}

Outcome TestimonyActions::changeState(const Actor &f_actor, int f_area_id, TestimonyChange f_change)
{
    using State = TestimonyRecorder::State;
    QList<Packet> l_shown;
    const auto l_change = [&](Action &f_action) -> Refusal {
        TestimonyRecorder &l_recorder = *f_action.area().testimonyRecorder();
        switch (f_change.state) {
        case State::Recording:
            if (l_recorder.state() == State::Recording) {
                return "Testimony recording is already in progress. Please stop it with /pause before starting a new one.";
            }
            l_recorder.clear();
            f_action.answer("Started testimony recording. The next IC message will be a title. Use /pause to stop recording.");
            break;
        case State::Playback:
            if (statementsIn(l_recorder) == 0) {
                return "Unable to start replay without prior testimony. Use /testify to start or load a testimony with the command: /loadtestimony.";
            }
            if (l_recorder.state() == State::Playback) {
                return "An examination is already running. Use /testimony to view the testimony.";
            }
            l_recorder.restart();
            l_shown = {ao2::SplashToClient{.splash = QStringLiteral("testimony2"), .variant = QStringLiteral("0")}.write(),
                       Packet(ao2::HEADER_MS, l_recorder.statementAt(0)->playbackFields())};
            return std::nullopt;
        case State::Stopped:
            l_shown = {ao2::SplashToClient{.splash = QStringLiteral("testimony1"), .variant = QStringLiteral("1")}.write()};
            f_action.answer("Testimony has been stopped. Use /examine to begin cross-examination.");
            break;
        case State::Add:
            if (statementsIn(l_recorder) >= m_settings.maximum_statements()) {
                return "Unable to add anymore statements. Please remove any unused ones.";
            }
            f_action.answer("The next IC-Message will be inserted into the testimony.");
            break;
        case State::Update:
            f_action.answer("The next IC-Message will replace the currently selected testimony line.");
            break;
        }
        l_recorder.setState(f_change.state);
        return std::nullopt;
    };
    return m_actions.run(CHANGE_TESTIMONY, f_actor, f_area_id, f_change, noPermissionNeeded, l_change, [&](const auto &, const ClientIdentity &) { return l_shown; });
}

Outcome TestimonyActions::removeStatement(const Actor &f_actor, int f_area_id, StatementRemoval f_removal)
{
    const auto l_change = [&](Action &f_action) -> Refusal {
        TestimonyRecorder &l_recorder = *f_action.area().testimonyRecorder();
        if (statementsIn(l_recorder) == 0) {
            return "Unable to delete statement. No statements saved in this area.";
        }
        if (f_removal.statement < 1 || f_removal.statement > statementsIn(l_recorder)) {
            return "Unable to delete statement. Go to the one you mean first.";
        }
        if (statementsIn(l_recorder) == 1) {
            return "Unable to delete the only statement. Use /testify to start a new testimony.";
        }
        l_recorder.remove(f_removal.statement);
        f_action.answer("The statement with id " + QString::number(f_removal.statement) + " has been deleted from the testimony.");
        return std::nullopt;
    };
    return m_actions.run(REMOVE_STATEMENT, f_actor, f_area_id, f_removal, noPermissionNeeded, l_change, nobodyIsTold);
}

Outcome TestimonyActions::load(const Actor &f_actor, int f_area_id, TestimonyFile f_file)
{
    const auto l_change = [&](Action &f_action) -> Refusal {
        if (!QDir(TESTIMONY_FOLDER).exists()) {
            return "Unable to load testimonies. Testimony storage not found.";
        }
        const std::optional<QString> l_name = sanitizedFileName(f_file.name);
        if (!l_name) {
            return INVALID_NAME;
        }
        QFile l_file(testimonyPath(*l_name));
        if (!l_file.exists()) {
            return "Unable to load testimony. Testimony name not found.";
        }
        if (!l_file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            return "Unable to load testimony. Permission denied.";
        }

        TestimonyRecorder l_loaded;
        QTextStream l_in(&l_file);
        for (int l_line_number = 1; !l_in.atEnd(); ++l_line_number) {
            const QString l_line = l_in.readLine();
            if (l_line.isEmpty()) {
                continue;
            }
            if (l_loaded.statementCount() > m_settings.maximum_statements()) {
                return "Testimony too large to be loaded.";
            }
            const std::optional<Statement> l_statement = Statement::fromSavedLine(l_line);
            if (!l_statement) {
                return "Unable to load testimony. Line " + QString::number(l_line_number) + " is not a statement.";
            }
            l_loaded.insert(l_loaded.statementCount(), *l_statement);
        }
        *f_action.area().testimonyRecorder() = l_loaded;
        f_action.answer("Testimony loaded successfully. Use /examine to start playback.");
        return std::nullopt;
    };
    return m_actions.run(LOAD_TESTIMONY, f_actor, f_area_id, f_file, noPermissionNeeded, l_change, nobodyIsTold);
}

Outcome TestimonyActions::save(Area &f_area, const QString &f_name)
{
    const TestimonyRecorder &l_recorder = *f_area.testimonyRecorder();
    if (statementsIn(l_recorder) == 0) {
        return {false, "Can't save an empty testimony."};
    }
    const std::optional<QString> l_name = sanitizedFileName(f_name);
    if (!l_name) {
        return {false, INVALID_NAME};
    }
    const QString l_path = testimonyPath(*l_name);
    if (QFile::exists(l_path)) {
        return {false, "Unable to save testimony. Testimony name already exists."};
    }
    QByteArray l_data;
    for (int i = 0; i < l_recorder.statementCount(); i++) {
        l_data += l_recorder.statementAt(i)->toSavedLine().toUtf8() + "\n";
    }
    if (const auto l_error = writeFile(l_path, l_data)) {
        return {false, "Unable to save testimony: " + *l_error};
    }
    return {true, "Testimony saved. To load it use /loadtestimony " + *l_name};
}

} // namespace akashi
