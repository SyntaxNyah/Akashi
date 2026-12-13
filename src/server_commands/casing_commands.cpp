#include "server_commands/casing_commands.h"

#include "akashi/command_context.h"
#include "akashi/command_spec.h"
#include "akashi/permissions.h"
#include "core/actions/area_actions.h"
#include "core/actions/evidence_actions.h"
#include "core/client_identity.h"
#include "core/command_service.h"
#include "core/server_context.h"
#include "core/server_settings.h"
#include "protocol/ao2/judge.h"
#include "protocol/ao2/names.h"
#include "protocol/packet.h"
#include "server_commands/moderation_commands.h"
#include "shared/files.h"
#include "world/area.h"

#include <QDir>
#include <QFile>
#include <QHash>
#include <QTextStream>

namespace akashi::commands {

void cmdDoc(CommandContext &f_context)
{
    if (f_context.argc() == 0) {
        f_context.reply("Document: " + f_context.server()->areaById(f_context.areaId())->document());
        return;
    }
    replyWith(f_context, f_context.server()->areaActions()->changeDocument(f_context.identity().actor(), f_context.areaId(), {f_context.arguments().join(" ")}));
}

void cmdClearDoc(CommandContext &f_context)
{
    replyWith(f_context, f_context.server()->areaActions()->changeDocument(f_context.identity().actor(), f_context.areaId(), {}));
}

void cmdEvidenceMod(CommandContext &f_context)
{
    replyWith(f_context, f_context.server()->evidenceActions()->changeAccess(f_context.identity().actor(), f_context.areaId(), {f_context.text("mod")}));
}

void cmdEvidenceSwap(CommandContext &f_context)
{
    const akashi::EvidenceSwap l_swap{{f_context.number("id1"), f_context.number("id2")}};
    replyWith(f_context, f_context.server()->evidenceActions()->swap(f_context.identity().actor(), f_context.areaId(), l_swap));
}

void cmdTestify(CommandContext &f_context)
{
    akashi::TestimonyRecorder *l_recorder = f_context.server()->areaById(f_context.areaId())->testimonyRecorder();
    if (l_recorder->state() == akashi::TestimonyRecorder::State::Recording) {
        f_context.reply("Testimony recording is already in progress. Please stop it with /pause before starting a new one.");
    }
    else {
        l_recorder->clear();
        l_recorder->setState(akashi::TestimonyRecorder::State::Recording);
        f_context.reply("Started testimony recording. The next IC message will be a title. Use /pause to stop recording.");
    }
}

void cmdExamine(CommandContext &f_context)
{
    akashi::TestimonyRecorder *l_recorder = f_context.server()->areaById(f_context.areaId())->testimonyRecorder();
    if (l_recorder->statementCount() - 1 > 0) {
        if (l_recorder->state() == akashi::TestimonyRecorder::State::Playback) {
            f_context.reply("An examination is already running. Use /testimony to view the testimony.");
        }
        else {
            l_recorder->restart();
            f_context.server()->broadcast(ao2::SplashToClient{.splash = QStringLiteral("testimony2"), .variant = QStringLiteral("0")}.write(), f_context.areaId());
            f_context.server()->broadcast(akashi::Packet(ao2::HEADER_MS, l_recorder->statementAt(0)->playbackFields()), f_context.areaId());
            return;
        }
    }
    else {
        f_context.reply("Unable to start replay without prior testimony. Use /testify to start or load a testimony with the command: /loadtestimony.");
    }
}

void cmdTestimony(CommandContext &f_context)
{
    akashi::TestimonyRecorder *l_recorder = f_context.server()->areaById(f_context.areaId())->testimonyRecorder();
    if (l_recorder->statementCount() - 1 < 1) {
        f_context.reply("Unable to display empty testimony.");
        return;
    }

    QString l_ooc_message;
    for (int i = 1; i < l_recorder->statementCount(); i++) {
        l_ooc_message.append("[" + QString::number(i) + "]" + l_recorder->statementAt(i)->message() + "\n");
    }
    f_context.reply(l_ooc_message);
}

void cmdDelete(CommandContext &f_context)
{
    akashi::TestimonyRecorder *l_recorder = f_context.server()->areaById(f_context.areaId())->testimonyRecorder();
    const int l_c_statement = l_recorder->statementIndex();
    if (l_recorder->statementCount() - 1 == 0) {
        f_context.reply("Unable to delete statement. No statements saved in this area.");
    }
    if (l_c_statement > 0 && l_recorder->statementCount() > 2) {
        l_recorder->remove(l_c_statement);
        f_context.reply("The statement with id " + QString::number(l_c_statement) + " has been deleted from the testimony.");
    }
}

void cmdUpdate(CommandContext &f_context)
{
    f_context.server()->areaById(f_context.areaId())->testimonyRecorder()->setState(akashi::TestimonyRecorder::State::Update);
    f_context.reply("The next IC-Message will replace the currently selected testimony line.");
}

void cmdPause(CommandContext &f_context)
{
    f_context.server()->areaById(f_context.areaId())->testimonyRecorder()->setState(akashi::TestimonyRecorder::State::Stopped);
    f_context.server()->broadcast(ao2::SplashToClient{.splash = QStringLiteral("testimony1"), .variant = QStringLiteral("1")}.write(), f_context.areaId());
    f_context.reply("Testimony has been stopped. Use /examine to begin cross-examination.");
}

void cmdAdd(CommandContext &f_context)
{
    akashi::TestimonyRecorder *l_recorder = f_context.server()->areaById(f_context.areaId())->testimonyRecorder();
    // The title does not count.
    if (l_recorder->statementCount() - 1 < f_context.server()->serverSettings()->maximum_statements()) {
        l_recorder->setState(akashi::TestimonyRecorder::State::Add);
        f_context.reply("The next IC-Message will be inserted into the testimony.");
    }
    else {
        f_context.reply("Unable to add anymore statements. Please remove any unused ones.");
    }
}

static const QString TESTIMONY_FOLDER = QStringLiteral("storage/testimony");

static QString testimonyPath(const QString &f_name)
{
    return TESTIMONY_FOLDER + "/" + f_name + ".txt";
}

void cmdSaveTestimony(CommandContext &f_context)
{
    // The permission is the spec's save_testimony requirement; /permitsaving
    // hands that permission to a person as a grant, so no session flag
    // and no inline check exist anymore.
    akashi::TestimonyRecorder *l_recorder = f_context.server()->areaById(f_context.areaId())->testimonyRecorder();
    if (l_recorder->statementCount() - 1 <= 0) {
        f_context.reply("Can't save an empty testimony.");
        return;
    }

    const std::optional<QString> l_testimony_name = sanitizedFileName(f_context.argument(0));
    if (!l_testimony_name) {
        f_context.reply("Invalid testimony name. Use only letters, numbers, dashes and underscores.");
        return;
    }
    const QString l_path = testimonyPath(*l_testimony_name);
    if (QFile::exists(l_path)) {
        f_context.reply("Unable to save testimony. Testimony name already exists.");
        return;
    }

    QByteArray l_data;
    for (int i = 0; i < l_recorder->statementCount(); i++) {
        l_data += l_recorder->statementAt(i)->toSavedLine().toUtf8() + "\n";
    }
    if (auto l_error = writeFile(l_path, l_data)) {
        f_context.reply("Unable to save testimony: " + *l_error);
        return;
    }
    f_context.reply("Testimony saved. To load it use /loadtestimony " + *l_testimony_name);
}

void cmdLoadTestimony(CommandContext &f_context)
{
    if (!QDir(TESTIMONY_FOLDER).exists()) {
        f_context.reply("Unable to load testimonies. Testimony storage not found.");
        return;
    }

    const std::optional<QString> l_testimony_name = sanitizedFileName(f_context.argument(0));
    if (!l_testimony_name) {
        f_context.reply("Invalid testimony name. Use only letters, numbers, dashes and underscores.");
        return;
    }
    const QString l_path = testimonyPath(*l_testimony_name);
    QFile l_file(l_path);
    if (!l_file.exists()) {
        f_context.reply("Unable to load testimony. Testimony name not found.");
        return;
    }
    if (!l_file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        f_context.reply("Unable to load testimony. Permission denied.");
        return;
    }

    akashi::TestimonyRecorder *l_recorder = f_context.server()->areaById(f_context.areaId())->testimonyRecorder();
    l_recorder->clear();
    int l_line_number = 0;
    QTextStream l_in(&l_file);
    while (!l_in.atEnd()) {
        const QString l_line = l_in.readLine();
        ++l_line_number;
        if (l_line.isEmpty()) {
            continue;
        }
        if (l_recorder->statementCount() > f_context.server()->serverSettings()->maximum_statements()) {
            f_context.reply("Testimony too large to be loaded.");
            l_recorder->clear();
            return;
        }
        const std::optional<akashi::Statement> l_statement = akashi::Statement::fromSavedLine(l_line);
        if (!l_statement) {
            f_context.reply("Unable to load testimony. Line " + QString::number(l_line_number) + " is not a statement.");
            l_recorder->clear();
            return;
        }
        l_recorder->insert(l_recorder->statementCount(), *l_statement);
    }
    f_context.reply("Testimony loaded successfully. Use /examine to start playback.");
}

void registerCasingCommands(CommandService &f_registry)
{
    f_registry.registerCommand(
        {.name = QStringLiteral("doc"), .permissions = {akashi::permission::casing_doc}, .description = QStringLiteral("Views or sets the document for the area."), .arguments = {Argument::rest("text").orNothing()}},
        cmdDoc, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("cleardoc"), .permissions = {akashi::permission::casing_cleardoc}, .description = QStringLiteral("Clears the document in the area.")},
        cmdClearDoc, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("evidence_mod"), .permissions = {akashi::permission::modify_evidence}, .description = QStringLiteral("Changes the evidence mod in the area."), .arguments = {Argument::choice("mod", {"ffa", "cm", "mod", "hidden_cm"})}},
        cmdEvidenceMod, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("evidence_swap"), .permissions = {akashi::permission::cm_evidence_swap}, .description = QStringLiteral("Swaps two pieces of evidence in the area."), .arguments = {Argument::number("id1").atLeast(0), Argument::number("id2").atLeast(0)}},
        cmdEvidenceSwap, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("testify"), .permissions = {akashi::permission::cm_testify}, .description = QStringLiteral("Starts testimony recording.")},
        cmdTestify, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("examine"), .permissions = {akashi::permission::cm_examine}, .description = QStringLiteral("Starts testimony playback.")},
        cmdExamine, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("testimony"), .permissions = {akashi::permission::casing_testimony}, .description = QStringLiteral("Lists the statements in the current testimony.")},
        cmdTestimony, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("delete"), .permissions = {akashi::permission::cm_delete}, .description = QStringLiteral("Deletes the currently selected testimony statement.")},
        cmdDelete, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("update"), .permissions = {akashi::permission::cm_update}, .description = QStringLiteral("Replaces the current testimony statement with the next IC message.")},
        cmdUpdate, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("pause"), .aliases = {QStringLiteral("end")}, .permissions = {akashi::permission::cm_pause}, .description = QStringLiteral("Pauses testimony recording or playback.")},
        cmdPause, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("add"), .permissions = {akashi::permission::cm_add}, .description = QStringLiteral("Inserts a new statement after the current one.")},
        cmdAdd, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("savetestimony"), .permissions = {akashi::permission::save_testimony}, .description = QStringLiteral("Saves the current testimony to a file."), .arguments = {Argument::text("name")}},
        cmdSaveTestimony, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("loadtestimony"), .permissions = {akashi::permission::cm_loadtestimony}, .description = QStringLiteral("Loads a saved testimony for playback."), .arguments = {Argument::text("name")}},
        cmdLoadTestimony, QStringLiteral("core"));
}

} // namespace akashi::commands
