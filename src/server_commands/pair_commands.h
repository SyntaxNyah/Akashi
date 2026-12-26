#pragma once

namespace akashi {
class CommandContext;
class CommandRegistry;
class PairGroups;
}

namespace akashi::commands {

// Pair groups: inviting, answering and what the admin of a group can change.
class PairCommands
{
  public:
    explicit PairCommands(PairGroups &f_groups);

    // It has to live as long as the commands are used.
    void registerIn(CommandRegistry &f_registry);

  private:
    void cmdGroupPair(CommandContext &f_context);
    void cmdPairLayout(CommandContext &f_context);
    void cmdPairName(CommandContext &f_context);
    void cmdPairFocus(CommandContext &f_context);
    void cmdPairOrder(CommandContext &f_context);
    void cmdPairRemove(CommandContext &f_context);

    PairGroups &m_groups;
};

} // namespace akashi::commands
