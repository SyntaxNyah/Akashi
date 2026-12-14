#include "server_commands/casing_commands.h"

#include "akashi/command_context.h"
#include "akashi/command_spec.h"
#include "akashi/permissions.h"
#include "commands/command_registry.h"
#include "core/actions/area_actions.h"
#include "core/actions/evidence_actions.h"
#include "core/actions/testimony_actions.h"
#include "core/client_identity.h"
#include "server_commands/command_helpers.h"
#include "world/area.h"
#include "world/testimony_recorder.h"

#include <functional>

namespace akashi::commands {

CasingCommands::CasingCommands(AreaActions &f_area_actions, EvidenceActions &f_evidence_actions, TestimonyActions &f_testimony_actions) :
    m_area_actions(f_area_actions),
    m_evidence_actions(f_evidence_actions),
    m_testimony_actions(f_testimony_actions)
{}

void CasingCommands::cmdDoc(CommandContext &f_context)
{
    if (f_context.argc() == 0) {
        f_context.reply("Document: " + f_context.area()->document());
        return;
    }
    replyWith(f_context, m_area_actions.changeDocument(f_context.identity().actor(), f_context.areaId(), {f_context.arguments().join(" ")}));
}

void CasingCommands::cmdClearDoc(CommandContext &f_context)
{
    replyWith(f_context, m_area_actions.changeDocument(f_context.identity().actor(), f_context.areaId(), {}));
}

void CasingCommands::cmdEvidenceMod(CommandContext &f_context)
{
    replyWith(f_context, m_evidence_actions.changeAccess(f_context.identity().actor(), f_context.areaId(), {f_context.text("mod")}));
}

void CasingCommands::cmdEvidenceSwap(CommandContext &f_context)
{
    const akashi::EvidenceSwap l_swap{{f_context.number("id1"), f_context.number("id2")}};
    replyWith(f_context, m_evidence_actions.swap(f_context.identity().actor(), f_context.areaId(), l_swap));
}

void CasingCommands::changeTestimony(CommandContext &f_context, TestimonyRecorder::State f_state)
{
    replyWith(f_context, m_testimony_actions.changeState(f_context.identity().actor(), f_context.areaId(), {f_state}));
}

void CasingCommands::cmdTestify(CommandContext &f_context)
{
    changeTestimony(f_context, TestimonyRecorder::State::Recording);
}

void CasingCommands::cmdExamine(CommandContext &f_context)
{
    changeTestimony(f_context, TestimonyRecorder::State::Playback);
}

static void cmdTestimony(CommandContext &f_context)
{
    akashi::TestimonyRecorder *l_recorder = f_context.area()->testimonyRecorder();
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

void CasingCommands::cmdDelete(CommandContext &f_context)
{
    const int l_statement = f_context.area()->testimonyRecorder()->statementIndex();
    replyWith(f_context, m_testimony_actions.removeStatement(f_context.identity().actor(), f_context.areaId(), {l_statement}));
}

void CasingCommands::cmdUpdate(CommandContext &f_context)
{
    changeTestimony(f_context, TestimonyRecorder::State::Update);
}

void CasingCommands::cmdPause(CommandContext &f_context)
{
    changeTestimony(f_context, TestimonyRecorder::State::Stopped);
}

void CasingCommands::cmdAdd(CommandContext &f_context)
{
    changeTestimony(f_context, TestimonyRecorder::State::Add);
}

// /permitsaving lets a player do this.
static void cmdSaveTestimony(CommandContext &f_context)
{
    replyWith(f_context, TestimonyActions::save(*f_context.area(), f_context.argument(0)));
}

void CasingCommands::cmdLoadTestimony(CommandContext &f_context)
{
    replyWith(f_context, m_testimony_actions.load(f_context.identity().actor(), f_context.areaId(), {f_context.argument(0)}));
}

void CasingCommands::registerIn(CommandRegistry &f_registry)
{
    f_registry.registerCommand(
        {.name = QStringLiteral("doc"), .permissions = {akashi::permission::casing_doc}, .description = QStringLiteral("Views or sets the document for the area."), .arguments = {Argument::rest("text").orNothing()}},
        std::bind_front(&CasingCommands::cmdDoc, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("cleardoc"), .permissions = {akashi::permission::casing_cleardoc}, .description = QStringLiteral("Clears the document in the area.")},
        std::bind_front(&CasingCommands::cmdClearDoc, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("evidence_mod"), .permissions = {akashi::permission::modify_evidence}, .description = QStringLiteral("Changes the evidence mod in the area."), .arguments = {Argument::choice("mod", {"ffa", "cm", "mod", "hidden_cm"})}},
        std::bind_front(&CasingCommands::cmdEvidenceMod, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("evidence_swap"), .permissions = {akashi::permission::cm_evidence_swap}, .description = QStringLiteral("Swaps two pieces of evidence in the area."), .arguments = {Argument::number("id1").atLeast(0), Argument::number("id2").atLeast(0)}},
        std::bind_front(&CasingCommands::cmdEvidenceSwap, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("testify"), .permissions = {akashi::permission::cm_testify}, .description = QStringLiteral("Starts testimony recording.")},
        std::bind_front(&CasingCommands::cmdTestify, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("examine"), .permissions = {akashi::permission::cm_examine}, .description = QStringLiteral("Starts testimony playback.")},
        std::bind_front(&CasingCommands::cmdExamine, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("testimony"), .permissions = {akashi::permission::casing_testimony}, .description = QStringLiteral("Lists the statements in the current testimony.")},
        cmdTestimony, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("delete"), .permissions = {akashi::permission::cm_delete}, .description = QStringLiteral("Deletes the currently selected testimony statement.")},
        std::bind_front(&CasingCommands::cmdDelete, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("update"), .permissions = {akashi::permission::cm_update}, .description = QStringLiteral("Replaces the current testimony statement with the next IC message.")},
        std::bind_front(&CasingCommands::cmdUpdate, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("pause"), .aliases = {QStringLiteral("end")}, .permissions = {akashi::permission::cm_pause}, .description = QStringLiteral("Pauses testimony recording or playback.")},
        std::bind_front(&CasingCommands::cmdPause, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("add"), .permissions = {akashi::permission::cm_add}, .description = QStringLiteral("Inserts a new statement after the current one.")},
        std::bind_front(&CasingCommands::cmdAdd, this), QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("savetestimony"), .permissions = {akashi::permission::save_testimony}, .description = QStringLiteral("Saves the current testimony to a file."), .arguments = {Argument::text("name").from("testimony")}},
        cmdSaveTestimony, QStringLiteral("core"));

    f_registry.registerCommand(
        {.name = QStringLiteral("loadtestimony"), .permissions = {akashi::permission::cm_loadtestimony}, .description = QStringLiteral("Loads a saved testimony for playback."), .arguments = {Argument::text("name").from("testimony")}},
        std::bind_front(&CasingCommands::cmdLoadTestimony, this), QStringLiteral("core"));
}

} // namespace akashi::commands
