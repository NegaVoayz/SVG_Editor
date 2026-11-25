#include "Command.hh"

namespace {

Request parse_help(const Words& words) {
    expect(words.size(), 1, "help takes no operand");
    return Help{};
}

Request parse_exit(const Words& words) {
    expect(words.size(), 1, "exit takes no operand");
    return Exit{};
}

}  // namespace

void register_help_command(CoreCommandRegistry& commands) {
    commands.add_command("help", parse_help);
    commands.add_command("exit", parse_exit);
    commands.add_command("quit", parse_exit);
    commands.add_help(CommandSection::View, 60, "           help                   this list\n");
    commands.add_help(CommandSection::View, 70, "           exit | quit            leave the editor\n");
}
