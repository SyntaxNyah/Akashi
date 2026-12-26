#include "server_commands/pair_commands.h"

#include "akashi/command_context.h"
#include "akashi/command_spec.h"
#include "commands/command_registry.h"
#include "core/client_identity.h"
#include "core/pair_groups.h"
#include "server_commands/command_helpers.h"

#include <functional>

namespace akashi::commands {

PairCommands::PairCommands(PairGroups &f_groups) :
    m_groups(f_groups)
{}

void PairCommands::cmdGroupPair(CommandContext &f_context)
{
    QList<int> l_players;
    for (const QVariant &l_player : f_context.value("players").toList()) {
        l_players.append(l_player.toInt());
    }
    replyWith(f_context, m_groups.invite(f_context.identity(), l_players));
}

void PairCommands::cmdPairLayout(CommandContext &f_context) { replyWith(f_context, m_groups.changeLayout(f_context.identity(), f_context.argument(0))); }
void PairCommands::cmdPairName(CommandContext &f_context) { replyWith(f_context, m_groups.rename(f_context.identity(), f_context.value("name").toString())); }
void PairCommands::cmdPairFocus(CommandContext &f_context) { replyWith(f_context, m_groups.changeFocus(f_context.identity(), f_context.value("player").toInt())); }
void PairCommands::cmdPairOrder(CommandContext &f_context) { replyWith(f_context, m_groups.changeOrder(f_context.identity(), f_context.value("player").toInt(), f_context.argument(1))); }
void PairCommands::cmdPairRemove(CommandContext &f_context) { replyWith(f_context, m_groups.remove(f_context.identity(), f_context.value("player").toInt())); }

void PairCommands::registerIn(CommandRegistry &f_registry)
{
    const QString l_owner = QStringLiteral("core");
    const auto l_add = [&](const char *f_name, const char *f_description, const QList<Argument> &f_arguments, const std::function<void(CommandContext &)> &f_function) {
        f_registry.registerCommand({.name = QString::fromLatin1(f_name), .description = QString::fromLatin1(f_description), .arguments = f_arguments}, f_function, l_owner);
    };
    const Argument l_player = Argument::number("player").from("person").meaning("the ID of a player");
    const Argument l_players = Argument::number("players").from("person").separatedBy(" ").meaning("the IDs of players");
    l_add("grouppair", "Invites players to your pair group. Without one it starts one, with you as the admin.", {l_players}, std::bind_front(&PairCommands::cmdGroupPair, this));
    l_add("accept", "Joins the pair group that you were invited to.", {}, [this](CommandContext &f_context) { replyWith(f_context, m_groups.accept(f_context.identity())); });
    l_add("deny", "Declines the invitation to a pair group.", {}, [this](CommandContext &f_context) { replyWith(f_context, m_groups.decline(f_context.identity())); });
    l_add("leavegroup", "Leaves your pair group.", {}, [this](CommandContext &f_context) { replyWith(f_context, m_groups.leave(f_context.identity())); });
    l_add("pairgroup", "Shows who is in your pair group.", {}, [this](CommandContext &f_context) { f_context.reply(m_groups.describe(f_context.identity())); });
    l_add("pairlayout", "Changes how your pair group is shown.", {Argument::text("layout").from("pair_layout")}, std::bind_front(&PairCommands::cmdPairLayout, this));
    l_add("pairname", "Names your pair group, or the next one that you start. Without a name it has none.", {Argument::rest("name").orNothing()}, std::bind_front(&PairCommands::cmdPairName, this));
    l_add("pairfocus", "Gives a player of your pair group the main stage.", {l_player}, std::bind_front(&PairCommands::cmdPairFocus, this));
    l_add("pairorder", "Moves a player of your pair group to the front or the back.", {l_player, Argument::choice("where", {"front", "back", "up", "down"})}, std::bind_front(&PairCommands::cmdPairOrder, this));
    l_add("pairremove", "Takes a player out of your pair group.", {l_player}, std::bind_front(&PairCommands::cmdPairRemove, this));
}

} // namespace akashi::commands
