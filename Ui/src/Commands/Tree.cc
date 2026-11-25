#include "Command.hh"

namespace {

Request parse_tree(const Words& words) {
    expect_between(words.size(), 1, 2, "tree takes an optional '<id>'");
    svg_editor::operation::ShowTree intent;
    if (words.size() == 2) intent.node = reference_of(words[1]);
    return svg_editor::operation::Operation{intent};
}

}  // namespace

void register_tree_command(CoreCommandRegistry& commands) {
    commands.add_command("tree", parse_tree);
    commands.add_help(CommandSection::View, 10,
                      "  view     tree [id]              the tree, the whole document by default\n");
}
