#include "CommandSelectors.hh"
#include "Command.hh"

namespace {

Request parse_move(const Words& words) {
    expect_between(words.size(), 4, 6,
                   "move takes '<id> <dx> <dy> [transform|params] [cascade|restrict]'");
    const CommandSelectors selectors = edit_selectors(words, 4, "move");
    return svg_editor::operation::Operation{svg_editor::operation::Move{
        reference_of(words[1]), length_of(words[2]), length_of(words[3]), selectors.target,
        selectors.scope}};
}

}  // namespace

void register_move_command(CoreCommandRegistry& commands) {
    commands.add_command("move", parse_move);
    commands.add_help(CommandSection::Change, 30,
                      "           move <id> <dx> <dy> [transform|params] [cascade|restrict]\n");
}
