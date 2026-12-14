#pragma once

#include "world/testimony_recorder.h"

namespace akashi {
class AreaActions;
class CommandContext;
class CommandRegistry;
class EvidenceActions;
class TestimonyActions;
}

namespace akashi::commands {

// The document, the evidence and the testimony of an area.
class CasingCommands
{
  public:
    CasingCommands(AreaActions &f_area_actions, EvidenceActions &f_evidence_actions, TestimonyActions &f_testimony_actions);

    // It has to live as long as the commands are used.
    void registerIn(CommandRegistry &f_registry);

  private:
    void cmdDoc(CommandContext &f_context);
    void cmdClearDoc(CommandContext &f_context);
    void cmdEvidenceMod(CommandContext &f_context);
    void cmdEvidenceSwap(CommandContext &f_context);
    void cmdTestify(CommandContext &f_context);
    void cmdExamine(CommandContext &f_context);
    void cmdDelete(CommandContext &f_context);
    void cmdUpdate(CommandContext &f_context);
    void cmdPause(CommandContext &f_context);
    void cmdAdd(CommandContext &f_context);
    void cmdLoadTestimony(CommandContext &f_context);

    void changeTestimony(CommandContext &f_context, TestimonyRecorder::State f_state);

    AreaActions &m_area_actions;
    EvidenceActions &m_evidence_actions;
    TestimonyActions &m_testimony_actions;
};

} // namespace akashi::commands
